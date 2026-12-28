# Mesh slicing: cut an enemy along the blade's plane

> **2026-12-22: the way changed.** The next section is what is built now: his meshes are really split and drawn in
> the game's own draws, any number of pieces. The 2026-12-11 research below it (a geometry shader that clips, one cut,
> the upper half gone) is kept for its facts and its triggers; its verdict on real splitting (1c) is overturned, and
> its stages 1 to 3 are not to be continued.

# 2026-12-22: really split, in the game's own draws

The owner: "It's time to start working complete mesh slicing, for now it should be something that triggers on kill and
stays live until rag doll and mesh is freed, allowing to bambo slice enemies into other little meshes."

**State:** built and proven offline (`slice_pieces_selftest`, `slice_pieces_gpu_selftest`, and by hand on the player's own copy of four
enemy models). Stage R2, the whole thing joined and shipped ON as `slice.txt kill`, is "R2: a killed man, sliced" below.
**Seen in the headset on 2026-12-22 (bout 410): the first cut and cutting the pieces again both work.**
From its log [live]: 6 bodies opened, 3 of them cut, 8 cuts, the most 5 in one man (8 pieces in the physics, 7 drawn); the first cut on the screen 194 to 273 ms
after the stroke; 20 to 34 MB of CPU memory a man, 145 MB for four with the worker's own; 1 to 16 lines left open a cut.
Not tried yet: a camp of ten, the bodies left alone for minutes, more than four men at once.
**2026-12-28, WIP, never run in the game:** closed cuts, flesh, the killing stroke through him by default, pieces thrown by the swing: "The next step" below.

Tags: **[static]** read in the exe (v1053.9.1110.1020), the game's shaders or the player's packages; **[trace]**
`draw_trace_4.log` (2026-12-16); **[live]** seen in the headset or a bout's log; **[guess]** not checked.

## The decision

**Way B: split his buffers and draw them in the game's own draws**, with one step more than planned: all the pieces of
a part go in ONE draw. Each part's mesh is replaced by one of ours in the game's vertex layout; every vertex's joints
are renumbered into one palette of ours that has a block of rows for every piece. The pieces move apart by their rows
alone.

| | Clip in a geometry shader (A) | **Split buffers (B, built)** | Our own painter (C) |
|---|---|---|---|
| Cuts in any pose, one after the other | each later cut mapped back to a reference pose, 8 planes at most, on concave bodies wrong parts kept | **exact: a cut is geometry; no limit but memory** | exact |
| Draws | pieces x parts x passes | **as many as before the cut** | one a part, our own pass |
| Light, shadows, velocity, both eyes | the G-buffer only without every pass's matrices | **the game's own: it draws him** | none of them |
| Hooks | root signatures, every pipeline, a GS per vertex shader | **none new** (Headwear's two sites, Decap's five) | none |
| NVIDIA's compiler | new shaders | **no shader of ours** | ours exist |
| Pieces that fall apart by themselves | no | **yes** (connected parts) | yes |

**What would prove it wrong:** (1) his meshes' CPU copies are not readable at a kill (the log's `left out: ... its
vertices are not in CPU memory`), then the same data must come from the player's install, as HeroBody.h reads Jin's; (2) his draws do not come
through sites A and B with our mesh (`DRAWN AS n PIECES ... main view 0`); the flying head's do [live].

**C, honestly:** the body would lose the sun, the shadows, the fog and the grade at the first cut: a visible change of look, worst at
night and indoors. Not worth it while B works.

## What the old verdict had wrong

| 2026-12-11 (section 1c) | Now |
|---|---|
| "Vertex and index buffers are default-heap ... reading them back means mapping GPU addresses" | The mesh has its data in CPU memory too: `[mesh+0x60]` its stream table, `[mesh+0x58]` its indices, which the game's maker `+0x9D3180` uploads. The file stays mapped while its detail class is loaded [static: `+0x7C0020`, `+0x7C2092`, `+0x7C4BB4`; at a kill: guess] |
| "drawn partly through ExecuteIndirect with counts in GPU memory" | Skinned people are plain `DrawIndexedInstanced(n, 1, start, 0, 0)` [trace: Jin's head at 82452, 14715, 6624, 3996... indices, in the main pass and the shadows; static: `+0x50D7A0`] |
| "the vertex format is unknown" | Known, over all 12,251 skinned meshes of the always loaded package (below) |
| "drawing it needs the game's PSO, root signature, every binding" | The game draws our mesh itself: a draw takes a mesh pointer |
| "his draws couldn't be told apart" | The draw record names him (binding `+0x68`), and `+0xAAE0C0` calls D3D12 at once on the same thread and list [static] |

## How the game draws a part of him [static, unless tagged]

1. **The record** (0x80 bytes; two skinned loops, sites A `+0x647341`, B `+0xAAFC74`): `+0x10` binding, `+0x18` part, `+0x20` override (streams a
   compute job made: his simulated cloth), `+0x40` world matrix. The loop skips a mesh with no triangles (`[mesh+0x18]`, 24 bits: 0 while not streamed in).
2. **The part** (0x20 bytes at `[binding+0x70]`): `+0` its mesh, `+8` its material, `+0x10` bit 0 hidden, `+0x16` its skin record.
3. **The binder** `+0xAAD940`: the 0x94-byte block: the palette's index in the descriptor heap (`+0x14`), the last frame's
   (`+0x54`), the joints' and weights' streams (`+0x24`, `+0x34`), the last place's stream.
4. **The draw** `+0xAAE0C0(renderer, context, record)`: `[mesh+0x68]` holders (0x20 each), the first `[mesh+0x9C]` as vertex buffers, `[mesh+0x78]` as the
   index buffer (16 bits when its stride is 2), then `DrawIndexedInstanced([mesh+0x98], ...)`.
5. **The vertex shader** (SM 6.6 DXIL): places, normals, UVs from the input assembler; joints `Buffer<int4>` and weights
   `Buffer<float3>` from the heap at `SV_VertexID`; the palette a `StructuredBuffer` of 48 bytes at row `j < -1 ? start - 2 - j : j`; w0 = 1 - (w1 + w2 + w3).
   So a joint number is a 16-bit row of any palette: that is what lets one draw hold every piece.
6. **The mesh** is 0xB0 bytes: `+0x20`/`+0x2C` box, `+0x38` offset, `+0x44` scale, `+0x4D` detail class, `+0x50` key, `+0x58` index data, `+0x60` stream table
   (24 bytes: data, format, stride, count), `+0x68` holders, `+0x70` streams, `+0x78` index holder, `+0x98` indices, `+0x9C` inputs, `+0x9E` first skin stream, `+0x9F` end.

**The layouts** (12,251 meshes; at most 41,031 vertices, so 16-bit indices always do): joints 4 x s16 and weights 4 x u8 are always the last two streams, each alone. Before them, interleaved
in blocks: place (3 x s16 and its sign, or 3 x f32), normal and tangent (10:10:10), UV (2 halves), colour (4 x u8). 67% are exactly place+sign | normal+tangent | UV | joints | weights.
`PlanStreams` takes the blocks by the game's own rule; bytes this code does not know come from the nearest vertex.

**Making and letting go:** `+0x9D3180(mesh)` makes every buffer from the table's CPU data (pools with locks, the copies queued for the frame [static]);
`+0x7E23A0(holder)` puts a buffer and its descriptor on the frame's release list. It first lets go of what the mesh had, so our
copy of the 0xB0 bytes MUST get empty holders (`MakeOurs`, tested).

**His simulated cloth and hair:** those vertices (joints under -1) read rows only the GPU writes. In a cut body each particle takes the joints of the skin nearest it in the bind pose
(`Rebind`), and the record's override is dropped. The cloth stops swinging at the first cut and hangs as authored: a small jump in that frame [guess: how visible].

## What a frame does

| Where | What | Cost |
|---|---|---|
| Our worker, once a man | copy his meshes, decode, bind the cloth | see "Measured" |
| Our worker, a cut | cut, pack the parts that changed | see "Measured" |
| His palette's size hook (`OnSize`) | the game's maker on our meshes, 0.35 ms a frame at most; when all are made, the cut is on from the NEXT frame; the two palettes change places | nothing after |
| Sites A/B (`OnSite`) | the record copied to this thread, its part ours | two small copies a draw of his |
| The binder's hooks (`PaletteOf`) | our palettes' indices | - |
| His rows' hook (`OnFill`) | each piece's rows asked (`PoseFn`), made relative to the camera, uploaded | 0.002 ms + 6 to 29 KB |

The cut's first frame: a new piece's last-frame rows are its parent's (`CarryRows`), so no motion vector jumps.

**A real enemy's counts:** what one man WEARS was in no log or capture, so it is unknown; the proof's `copied from CPU memory` line gives it. Known [static]: the four test definitions have 109 to 422 groups and 465 to 2,243
meshes over all outfits and classes; one mesh has at most 41,031 vertices. The test bodies below are the 12 largest groups of a definition, so more than anyone wears.

**Measured** (four enemy models from the player's copy, their 12 largest groups at the finest class: 118,000 to 282,000 vertices, more than one man wears; the machine busy, idle priority):

| | Once a man | Each cut | A frame |
|---|---|---|---|
| Copy decoded | 12 to 27 ms (once 460 ms, the machine was compiling) | | |
| Cloth bound to the skeleton | 31 to 154 ms | | |
| Cut (the proof's own cutter) | | 9 to 82 ms | |
| Packed | | 15 to 90 ms, 4.7 to 11.9 MB | |
| Rows of all pieces (138 to 629) | | | 0.001 to 0.003 ms on the game's worker, 6 to 29 KB |

All but the last column is on our own worker. **Most of the cut's lines on these bodies did not close**: over the
18 test cuts 347 closed and 1,302 did not (a broken line can count more than once). The meshes are open sheets: with equal places
joined, 28 to 39% of the edges have a triangle on one side only, and 19 of the 166 parts have no such border [static]. The proof fills only the closed ones, so its cut faces WILL have holes; filling the rest is for the geometry track, and matters more than expected.

On the software device: 9 pieces take the same 3 draws as the whole body, 1.5 x the triangles (small test body; on the real ones 4 to 8% more vertices). The GPU's cost in the
game is not measured; the draws and the materials are the same, the caps are new pixels. The memory: about 40 bytes a vertex, 5 to 12 MB a body with every loaded class.

## Lifetime

| Event | What happens |
|---|---|
| A new cut | the old layout is kept 1 s after the new one is on, then its buffers go through the game's release list; meshes both use stay |
| He leaves the world (the section below) | the game's own notice, `+0x698720` ([CORPSE-LIFETIME](CORPSE-LIFETIME.md)): from that instruction nothing of ours draws or writes him; the slot is freed on the next camera update, the buffers 1 s later. Without that hook: seen on the next camera update (his model, its owner). His own meshes were never touched |
| His detail class changes | every class loaded at the first cut is cut too. A class loaded LATER is drawn whole beside the pieces, and counted (`uncut beside them: ... parts ...`) [guess: how often] |
| His meshes stream out | ours do not depend on them. While copying, the mesh is read again after its data and dropped when it changed |
| A load, fast travel | as leaving the world |
| A resolution change | nothing of ours depends on it |
| Device lost | the game does not recover either |
| A fault in any call or read | everyone is drawn whole, no more cuts until the game restarts, one line |
| Nine bodies | eight at once (`kMostDrawn`); the ninth is refused. Who makes room is the caller's: "Room" in R2 |
| His cutter's own data (`Use::context`) | good as long as a copy of the `Use` is there: the slot's (Open or Cut to Drop), each posted job's, the worker's while it runs one. `Hold` counts them; the owner frees it at 0. No time is waited for |

## The interface (src/render/SlicePieces.h, src/game/SliceDraw.h)

**A cut hands over** (on the slicing worker, `CutFn`): `Body` in, with each part's `Decoded` (bind places in metres, four joints and weights, lanes to interpolate) and
`CutMesh` (as cut so far), and the piece's rows as it lies. Out: `CutMesh` for each part (`added`: new vertices; `pieces`: an index list a piece) and `living`. A part it does not touch it leaves as it is, and that part's mesh is kept.
MeshCut.h fits as it is: `Mesh.position/joint/weight/attribute` past `sourceVertices` are `added`, `Piece.ranges` the lists, the lanes are `kLaneFrom` (Nearest, 1), three unit vectors (Direction, 3 each), UV (Lerp, 2), colour (Lerp, 4).
Its cap mesh is one part more (stage 3).

**A piece provides, every frame** (on the game's bone worker, `PoseFn`): for the joints asked, the joint's world matrix in that piece x its inverse bind, three rows of four floats, **centimetres, the world's place**.
No lock, no allocation. False keeps its last rows. `his` are the body's own rows, for a piece that still follows him. `ParentFn`: the piece it was cut from.

**The physics should also write his skeleton's pose** from the pieces (each joint from the piece that has most of it): what the game hangs on his joints (weapon, hat, quiver, arrows, blood) follows the skeleton, not our rows.

### Joining the other two tracks (done in R2, below)

- **`BuildBody` gets, a `MeshView` a part:** `Decoded.position` (float3, metres, bind), `Decoded.joint` (4 x u16; the cloth's particles already on the skeleton, as it asks),
  `Decoded.weight` (4 x float), `Decoded.lane` with 5 `Lane`s (`Nearest` 1, `Direction` 3 x 3, `Lerp` 2, `Lerp` 4), `RawMesh.index` (u16). `clockwise`: [guess], one look at a cap tells.
  Its palette is metres: our rows' last column x 0.01, less the body's own place.
- **One `meshcut::Body` a detail class, never all classes in one.** The classes lie on top of each other, so its welding, touching and caps would join them; and 400,000 triangles is
  its limit (the four test bodies have 112,000 to 337,000 in ONE class). The same plane and palette then go to each class.
- **Piece ids are ours to match:** each class finds its own pieces, and the physics has its own. The id that counts is the physics'; each class's piece takes the one that `pieceOf[side][role]` gives for its main joint's role.
- **`capMesh`:** until R3 its vertices go to the end of one part's `added` (they have joints and weights). In that part's material.
- **The physics' 17 roles** are not enough by themselves: a `PoseFn` is asked every joint the piece's skin follows (about 40 of the 300 to 650), so each joint needs its role and its fixed place under it, as RagdollGame writes his palette now.
- "Each piece its own palette": its own block of rows in the one buffer. 4,096 rows; 15 pieces of a real body took 600.

## When the game frees him

**The end of his entity frees his model at once; no count holds it** [static].

1. `+0x849E30(entity)` ends an entity and its tree. For each one (`+0x84A150`): `[entity+8]` + 1, flag 8 at `+0xE2`, vtable `+0x130`, then - 1, and the object's memory goes at 0 (`+0x7E0560`).
2. His vtable's `+0x130` is `+0x698720`, over the scene object's own `+0x58CE40`. That one takes his model `[person+0x2E8]`, calls `+0x9D7E00` on it (frees it, no count asked) and writes 0 there.
3. So a reference on the person (`+8`) keeps his memory, **not** his model. The same call is made when his model is swapped (`+0x58FCCD`), and there his palette `[person+0x278]` is freed too (`+0x59001A`). Where the end frees the palette was not followed.

**What set it off** [live, the logs of bouts 405, 407 and 409; every body the ragdoll or the flying head lost]:

| What | Bodies | When |
|---|---|---|
| A load, or the player's own body replaced (`a new pawn` in the same 10 ms) | 14 lines | everyone at once, 5 to 50 s after death. 409's 20.0 s is one |
| **The mod itself**: `spawn: roster ... ended: 3 of our 3 person(s) of its group ended with it` | 3 | 36 ms before. **409's 0.3, 3.6 and 3.7 s are this**: SpawnSystem's `RosterEnded` ends the people the mod added when the game ends their roster |
| Neither | 8 lines, one place | one after the other from 18:51:16 to 18:51:27, 18 to 87 s, while the player ran off (his weapon lay 70 m away): the game's own, perhaps the group going out of range [guess] |

**Holding him:** the first is a load: nothing to hold. The second is our own rule (it stopped crashes 8 and 10: a person outliving the group he was made from), so it must not simply be dropped; ending the dead ones a
little later is worth trying, with those crashes in mind. The third: unknown what decides. **What would settle it:** a read-only hook on `+0x58CE40` that logs, for a dead man, the return addresses
above it, his distance and whether his roster ended. **Not looked for:** a list or a cap of dead men (the exe's names have none that says so).

**Without a hold** the pieces could outlive him only by riding another live skinned model's draws, or a painter of our own (C). Neither is built.

## R2: a killed man, sliced (`slice.txt` with `kill`, as shipped)

**State (2026-12-22):** wired and proven offline (`slice_kill_selftest`: a made-up body in the game's vertex layout, a real ragdoll and real pieces under it). **Not run in the game once.**
The rules are in `src/game/SliceKill.h` (pure), the game's side in `SliceKillGame.cpp`, the corpse's in `RagdollGame.cpp` (`Slice`, `RunPieces`).

| When | What happens |
|---|---|
| The player's blade (or a finisher) kills him | the ragdoll takes him as before, and he is **opened**: BodyPieces.h has his 12 solids, and his meshes are copied and prepared on the worker, before any cut |
| The next image | the blades' last 0.4 s are read against him, so the killing stroke itself cuts him if it goes through. Then most of the death's throw is taken back (`thrown`: a third stays) |
| A stroke cuts a piece | at once in the physics: new pieces, and an order (the plane, his pose then, which piece each limb's skin goes to on each side). Blood through gash.txt's own path |
| Until the cut is on the screen | the ragdoll goes on having him and the pieces are carried with it (`Sliced::Carry`); he is drawn whole. The worker does **every** order that waits, so a stroke during a cut is never lost |
| The first image with the pieces | they are drawn just where he is drawn then (`shown`); from the next pose job the ragdoll stands still and BodyPieces moves them |
| After | his skeleton is written from the pieces (each limb from the heaviest piece that has it), so his weapon, hat and arrows follow; hands, feet and other corpses push each limb's heaviest solid; a 5 x 5 grid of ground rays, 5 rays an image |
| He leaves | the game's notice; or a load, or the mod's unloading. He is never handed back, never leashed, never freed by us for being far |

**Fail safe:** whatever is refused before his first cut is on the screen (no palette hooks, his meshes not in CPU memory, a joint with no bind, a cut the mesh cannot take) ends the slicing of that man with one line, and his death goes on as it was.
A LATER cut that cannot be drawn: he stays in the pieces he is in, those it would have parted move as one, and he is cut no more.

**Limits:** 4 men take cuts at once (`bodies`), 8 lie in pieces in all ("Room" below). 32 cuts and 32 pieces a man, 72 pieces of those who take cuts. No more cuts past 3,200 of the palette's 4,096 rows or 56,000 of a mesh's 65,535 vertices.

### Room

The game keeps a body until it is 70 m away and unseen, and one in pieces is not handed back, so a camp would fill every place. The rule is `MakeRoom` (SliceKill.h, pure):

1. Four take cuts already: the oldest in pieces that **lies still** SETTLES. He stays drawn in his pieces, takes no more cuts, and gives his meshes' and the cutter's CPU memory back (freed on our worker: it takes about 5 ms).
2. None lies still: the oldest one **nobody has cut** is an ordinary corpse again.
3. Neither: the kill waits up to 10 s, and the first that comes to rest settles. He is a ragdoll meanwhile and can be cut from then on; the stroke that killed him is not read any more. After 10 s his death is as before.
4. Eight in all: one that settled is LET GO, drawn whole by the game again. Never one within 10 m of the camera while another is farther; then one behind the player; then the farthest.

A settled body that sleeps has no physics step: its last skeleton is written, its rows are filled as every frame. A kick can still wake it.
**Ordinary ragdolls keep their six places** (`ragdoll.txt max`): bodies in pieces are not counted, and have eight slots of their own (`kMostLive` 14). The touch pass has more pairs for it: 14 corpses in one heap, all awake, 0.21 ms (0.28 without the ball round each); two that sleep are not compared.

**Memory** (made-up body of 131,664 + 33,200 + 8,448 vertices in three classes, about a real one's size; **not measured in the game**):

| | CPU | GPU |
|---|---|---|
| Open, no stroke yet | 64 MB (his meshes 29, the cutter's 35) | 0.4 MB (palettes) |
| After two strokes | 81 MB (32 and 50) | 7.8 MB, and the palettes |
| Settled | about 1 MB (rows) | the same |
| Our worker's scratch, one for all, freed when nobody is open | 46 MB | |

The samurai's own meshes (`mesh_cut_selftest --install`, one class, up to 25,000 triangles a mesh): the cutter's part 7 to 14 MB, 8 to 16 after ten cuts, the scratch 20 to 23.

**Who owns what:** the head or the arm the killing blow took is the flying piece's (`PartTaken`), and stays. Once he is opened, a blade in his neck or arm is a stroke like any other; the dismemberment is not asked again. The shaped deaths (KillShape.h) play until the cut is on.
A dismemberment that left his joints with no shape makes the opening refuse (`a role's matrix is not a pose`).

**Not done:** a detail class loaded later is drawn whole beside the pieces (R5). There is no sound of its own at a cut (corpse_hits.txt's plays).

**Words** after `kill`: `off`, `bodies <1-4>` (how many take cuts at once), `thrown <0-1>`, `blood on|off`, and BodyPieces.h's tuning (`speed`, `cover`, `apart`, `slip`, `stand`, `hold`, ...). Read live, except that `kill` must be there at the start.

### The headset test (5 steps)

1. Start with the file as shipped. The log must have `slice kill: slice.txt `kill` ON` and `slice draw: ready`.
2. Kill one swordsman in daylight with one hard level stroke through the belly. Look for two halves within about a quarter of a second, **no jump or whole man for an image** when they part, the same in both eyes, two shadows.
3. Cut him again while he falls and when he lies: a leg, the chest, a piece already cut. Do two quick strokes one after the other: both must show.
4. Look at the cut faces, his weapon and hat (they must stay with a piece), and the pieces at rest: nothing trembling, nothing in the ground. Kick one.
5. A camp: kill and cut ten in a row. Every one must open (some a few seconds late), the ordinary deaths must look as before, and the ones lying must stay as they lie. Then walk 100 m away and come back, then load a save. Nothing may hang in the air, no crash.

| Line | Means |
|---|---|
| `slice kill: X killed by the player's blade: his body is opened for cuts` | the trigger |
| `slice draw: X is OPEN for a cut: 3 detail classes, J joints (N of them given to the nearest limb) (T ms on the worker)` | his meshes are ready; T is how long the first cut would wait |
| `slice kill: X CUT 1: piece 7 into 2 by the katana at 9.1 m/s, 610 cm2 of flesh (the killing stroke); ...; his throw eased` | the physics cut him |
| `slice kill: X mesh cut 1: 5 lines capped (1 across a gap, 2 filled inside open ones), 9 LEFT OPEN, ...; 3 of 3 detail classes divided (T ms on the worker)` | **the numbers to bring back**: open lines are holes you can look into. `0 of 3 ... divided` with a cut that shows: torn out by its joints |
| `slice kill: X his first cut is ON THE SCREEN 180 ms after it was made` | how late it looks |
| `slice draw: X DRAWN AS 2 PIECES ...: main view A, shadows B` | both above 0 |
| `slice kill: X a stroke did NOT cut piece 9: not through (4.0 m/s, through 41% of it)` | why a stroke did nothing |
| `slice kill: X no longer cut: ...; his death goes on as before` | the fail safe, with its reason |
| `slice kill: X is open: he holds 64.1 MB of CPU memory (...) and 0.4 MB of the GPU's; all: 1 open, 0 settled, ...` | **bring back**: the real sizes; also at the first cut and at each settling |
| `slice kill: X SETTLES (a new kill needs his place, ...)` | room was made; he must look the same |
| `slice kill: X killed by the player's blade: NOT opened yet, he waits up to 10 s ...`, then `X waited 2.1 s for a place: his body is opened for cuts now` | four are open and all still move |
| `slice kill: X is LET GO, he is drawn whole again: ... N cm from the camera, behind the player` | the ninth body; you should not see it |
| `slice draw: X no longer cut: the game took him out of the world (its own notice)` | the ordinary end |

## The next step (2026-12-28): closed cuts, the killing stroke, flesh, and pieces that fly

**State: WIP, stopped on 2026-12-28.** The headers compile in the self-tests; **the DLL was never compiled with it**, and nothing of it was seen in the headset. `mesh_cut_selftest` and
`slice_pieces_selftest` pass; `slice_kill_selftest` fails 12 of 314 checks (nine are the holes under "Left open") and `body_pieces_selftest` 8 of 629 (the throw).

### What the open lines were

Bout 410's log names its victims' models by their part counts (672 and 786 parts, 653 and 656 joints), so the same men could be put
together offline from the player's install and cut there, with a ragdoll's poses. Over 59 random strokes the same man left 15.5 lines open a cut there, as in the headset (15 in the log's first cut), and 12.6% of the pixels of a cut face, seen from in front and
from the sides, looked into him.

| Kind of line | Share | What is done now |
|---|---|---|
| Sheets of cloth one inside the other round the trunk (coat, belt, shirt, trousers, skirt), each open somewhere: a front, a hem, a border | most | **one face over the whole body**, out to the outermost of them |
| Borders between his parts (a sleeve in a glove, trousers in a boot, two halves that share no edge) | some | the same face; an opening up to 5 cm is closed over, 10 cm where nothing else would close |
| **The skin of the head and neck: not cut at all.** Its mesh has more streams than the others (a face's shapes), and was left out for it; it hung whole beside the pieces | 1 part a man, 6 classes | its joints and weights are found like the others', the rest is not needed by a draw |
| Loose cards: hair, beards, brows, tassels | many short lines | nothing: they are open by nature. The game's demon masks have hair of loose cards: 56 to 86 short lines a plane, which is the likely cause of the 317 open lines of bout 411 (09:56:52) |
| A loose sheet that stands clear of him (a skirt's tail) | few | nothing |
| **No line at all: a piece torn out by its joints**, because the cutter had put two limbs' skin in one part | 1 cut in 6 | each connected part of the skin goes to its own limb |

**The hidden body under the clothes was looked at and not used:** every model has a whole skin (torso, legs, upper arms) as hidden groups, but whether
the game keeps those in memory is not known, and once the cut face reaches the cloth nothing behind it can be seen.
**Also rejected:** closing line by line with wider gaps (it joins the wrong ends), and a star-shaped core (`Options::core` until now: a ring of 1 to 5 cm
round it stayed open, the largest part of what one could look into).

**How it is found** (MeshCut.h `Bodies`): on a grid of 6 mm in the plane, whatever a ball of 2.5 cm cannot reach from outside the lines is the body. Its
border is put back on the outermost line's own vertices, so nothing shows beside it. Each limb has a face of its own (two thighs in one skirt), and the space
between a skirt and a leg is not flesh. A limb that is one closed line keeps its exact, watertight face.

| Same man, same 59 strokes | v0.4.1 | Now |
|---|---|---|
| Lines left open a cut | 15.5 | 0.4 |
| Pieces torn out by their joints (all six classes) | 63 | 0 |
| Pixels that look into him | 12.6% | 7.6% |

**Left open, known causes (none of them built):**

1. **A face given to a piece that is not there.** `Flesh` (SliceKill.h) takes every role whose two sides differ, also roles the cut piece has no flesh of, so part of a second cut's face goes to another
   piece and a triangle stays open. Wanted: `CutRecord::cutRoles` copied into `Order`, and only those roles.
2. **A limb that comes off at a joint no plane went through** (a slanted cut through chest and shoulder: the arm's slab parts from the trunk at the shoulder). Its sleeve ends there in an open tube. Wanted: such
   an order made into two, the second with a plane across the limb at that joint, only that role divided.
3. Skirt tails seen from inside: open by nature; whether the game draws their backs is not known.

### The killing stroke goes through him

The owner: "make slicing the default so when enemies die they get sliced". In bout 411 the stroke that killed did not cut the body in 13 of 25 kills: the blade in the hand is
often short of the far side (9%, 51% "through him") or past him before his ragdoll begins.

- **A firm killing stroke is carried through** (`CarryThrough`, SliceKill.h): the plane of the blade and its motion, where it met him, through the limb or the trunk it met.
  If only a shaving would come off there, a little nearer the middle. Not again where his own stroke has cut.
- **Not firm, and not sliced by it:** a thrust, under 6 m/s (`firm`), a blade drawn along itself, a boss or a duelist, a blow that took his head or a limb, and any death that is not the
  player's own blade (an arrow, a fire, a fall, a finisher). Such a body is open for later strokes as before.
- **Sooner on the screen.** Bout 411, 09:56:24, the stroke to the screen, 1151 ms: his ragdoll began and the stroke was read 78, his meshes copied 28, **prepared 695**, cut 79, packed 21, **133 meshes made a slice a frame 324**.
  (The rest is waiting between them.) The new times are not measured: the machine was busy with a VR game when it ran.

| What | Why it is quicker |
|---|---|
| His meshes are copied and prepared **while he lives** (`slicedraw::Ready`): when the blade comes at him, or a hit has not killed him | nothing of that is left to do at his death. Two men at most, 20 s; only the worker has them, no hook knows him, and nothing of ours reads him later. At his death it is taken only if he still shows the same meshes |
| The cutter no longer weighs his loose shells or finds what rests on what | the physics has both |
| The first cut is made in the same job as the opening | one or two frames less |
| The meshes of the detail class he is drawn in are made first, and the cut is on then; the others follow | 133 to 214 meshes at 0.35 ms a frame took 6 to 9 frames |
| One who still moves but was not cut for 2 s makes room for a new kill | a fifth kill in a fight was not sliced |

### Flesh (R3)

- The faces are drawn with **his own gore**: the cap the game shows on an arm that was cut off (NeckCaps.h has it for 33 groups; the right arm's, as a flying head takes the left). It is
  copied with him although it is hidden; at his first cut the game's own group worker shows it, and from then on that part is drawn as our faces only.
- A limb's face is the whole disc, bones and all, stretched to its outline. The trunk's is the plain meat between the bones and the rim, at its own size, mirrored from cell to cell (SliceGore.h).
- **Only what is flesh:** a pad, a brim or a boot's rim beside a limb keeps its own look.
- **The game's Blood option off:** no gore is shown; the faces look like the skin and the cloth beside them, as in v0.4.1. So for a man with no measured cap. `flesh off` does the same.

### Thrown by the swing

The owner: "limbs and cut parts should fly with directions and force of swing". A piece gets a share of the blade's speed along its way (`swing` 0.3, at most `swing_most` 7 m/s) and a `lift` (2.5 m/s at
15 m/s of the blade; twice that from below, none straight down), both by how light it is: a hand all of it, half a man a quarter. Struck down, half of it goes out from under the blade. It
turns as the blade met it (`spin_most`). It never flies at the player's face, and never farther than `swing_far` (3.5 m) before it lands.
**How far is safe:** the flying head's 3.5 m and ragdolls 4 m from where the game has the body were seen drawn; farther is not known (R6). `swing_far` goes up to 10 to try it.

### Pieces underfoot

Feet, hands and blades now meet every solid of a body in pieces, not only each limb's heaviest (`Nudge`).

### The headset test (5 steps)

1. The game's Blood option on, daylight, `slice.txt` as shipped. The log's start must say `its faces flesh` and `a firm killing stroke (from 6.0 m/s) goes all the way through him`.
2. Kill three or four men with hard strokes: level, from the shoulder down, from below. **Each must come apart with the blow**, and the upper part go the blade's way. Then one with a thrust: he stays whole.
3. Look into the cut faces from the front and from the side, both halves: flesh to the edge of the clothes, no sky, no dark ring, the same in both eyes. Cut a neck and a shin: bones in the shin's face.
4. Cut hands and forearms off one who lies, then kick them; cut a piece again across its first face.
5. Turn the Blood option off, kill and cut one: no gore, the cuts still closed. Then a camp of five or more in a row, walk 100 m off and load a save: nothing hangs in the air.

| Line | Means |
|---|---|
| `slice draw: X is made READY for a cut while he lives: ...` | the swing found him; at his death `X was made ready 0.6 s ago: 168 parts as they were ...` |
| `slice kill: X the killing stroke is CARRIED THROUGH him, 80 ms after his death` | or `cut him by itself`, or `does not go through him: a thrust` |
| `slice kill: X his cut faces show HIS OWN GORE: an arm's cap, shown by the game's group worker (group #7, parts 12 to 17)` | the flesh |
| `slice kill: X mesh cut 1: 24 lines closed (22 of them under 1 face(s) over all of him), 2 LEFT OPEN (9 cm: loose cloth, hair) ...` | **the cm are what counts**: hair gives many short lines |
| `slice kill: X his first cut is ON THE SCREEN 120 ms after it was made, 190 ms after his death` | **bring back** |
| `slice kill: X a small piece of his is PUSHED by the player's foot, hand or blade` | the kick |

## The live proof: `slice.txt` with `halves`

Words: `halves [n]` (2 to 8 pieces, level cuts), `apart <cm>` (30), `height <cm>` above his lowest point (110, for 2), `cap off`. None of the old probe's hooks go in.
Every piece follows his own body, lifted by 30 cm times its number.

**Steps (under 5 minutes):**
1. Put `slice.txt` with the one word `halves` in the game folder. Start from the launcher, record.
2. In daylight, kill one swordsman with the blade (not the neck). Look at him from 2 m.
3. Look for: in half a second he is two halves, the upper 30 cm up, both falling as he falls; his own cloth and light on both; **two shadows**; the cut faces: expect holes you can look into, and his own cloth's texture smeared where they are closed (filling and gore come later); no smear or trail when he or you move; the same in both eyes.
4. Step back 15 m and return (his detail class changes): nothing should pop whole.
5. Walk away until he despawns, or load a save. Then change the word to `halves 6` and do it once more.

| Line (`slice draw: ...`) | Means |
|---|---|
| `ready: the game's mesh maker +0x9D3180, its let-go +0x7E23A0, the palettes' hooks made` | the calls were found |
| `X (...) killed: to be cut as soon as his pose is read` | the trigger |
| `X n of his N parts copied from CPU memory (classes 0/1/2/more: ...), V vertices ...; left out: ...` | settles the CPU memory guess, and which classes are loaded. `not in CPU memory` with 0 copied: way B needs the install's files |
| `X cut into 2 pieces: level at 110 cm ..., L lines closed, O open; cut T ms, packed T ms` | the worker's time |
| `X DRAWN AS 2 PIECES, T ms after the cut was asked: M meshes made by the game in T ms (the most in a frame T) ...; D draws: main view A, shadows B ...; uncut beside them: U: parts ...` | **A and B above 0: it works in both passes.** U above 0: parts whose class came later, or that another path refused; the numbers say which |
| `X no longer cut: he left the world (S s; ...)` | the lifetime; S is how long a corpse stays |
| `X no longer cut: a FAULT ...` | drawn whole from there on |

## Stages

| Stage | What | State |
|---|---|---|
| R1 | The split draw, the palette of pieces, the proof | built, offline proven |
| R2 | MeshCut.h as the `CutFn`, BodyPieces.h as the `PoseFn`, the stroke as the plane; again on a piece | built, offline proven, shipped on; **the headset next** |
| R3 | The gore on the cut faces: all caps of a body in one mesh, drawn by his own arm's hidden gore group (NeckCaps.h, shown as the flying head's cap is), its UVs from that cap | written 2026-12-28, WIP: the DLL not compiled |
| R4 | The first cut sooner: made ready before he dies, the class he is drawn in made first | written 2026-12-28, WIP: the DLL not compiled; left: a part all in the first piece keeps the game's own mesh |
| R5 | A class loaded later cut the same way (the strokes replayed on it) | not built; the log says if it is needed |
| R6 | Pieces far from his body are culled with his box [guess: as the flying head]; keep them near or grow the box | open |

**Others:** a brute, an animal or a boss needs nothing here (any skinned mesh of up to 1024 joints); his physics and where he may be cut are the other tracks'. A rigid part (its own model: a hat, a shield, a sword) is not cut.

---

# The research of 2026-12-11

> **Status (2026-12-11):** research; the stage-0 probe is built (`slice.txt`, read only,
> untested in the game: see "Stage 0 results (to fill live)"); stage 1 is built and untested
> (`slice.txt on`: the gate, the plane, captures and the GS variants as a link test; `visual on`,
> off by default, draws the lower part: see "Stage 1"). Tags: **[static]** read in the
> exe (`GhostOfTsushima.exe` v1053.9.1110.1020) or the mod's code, **[trace]** from
> `draw_trace_1.log` (2026-12-03) and `draw_trace_2.log` (2026-12-05) in the game folder, **[live]**
> from the game folder's `tsushimavr*.log` (10 logs, read 2026-12-11), **[hypothesis]** not checked.

The owner: "Research how we can extend dismemberment to cut meshes and split them when in mushin and
when swinging hard enough 2 handed."

So: beyond the game's fixed fragment rows (arms, the Halberdman's head: [DISMEMBER.md](DISMEMBER.md),
[DECAPITATION.md](DECAPITATION.md)), cut an enemy's body along the blade's real plane, for example
diagonally through the torso, and let the two halves come apart. Only for a Mushin kill or a hard
two-handed killing swing.

Builds on: [DISMEMBER.md](DISMEMBER.md), [DECAPITATION.md](DECAPITATION.md),
[HIT-REACTIONS.md](HIT-REACTIONS.md) (the pose hook `+0xB2E6AC`), [LIVE-RAGDOLL.md](LIVE-RAGDOLL.md),
[RAGDOLL.md](RAGDOLL.md), [HEADWEAR.md](HEADWEAR.md) and [HEAD-SHADOW-PLAN.md](HEAD-SHADOW-PLAN.md)
(the game's draw-record loops and the per-draw skip), [BODY-CULL-PLAN.md](BODY-CULL-PLAN.md) (a second
palette, the trace), [GAME-DEPTH-PLAN.md](GAME-DEPTH-PLAN.md), [MUSHIN.md](MUSHIN.md),
[SPAWN-NEVER-APPEARS.md](SPAWN-NEVER-APPEARS.md), `src/game/HeavySwing.h`, `src/game/DamagePower.h`.

## Summary

- **Recommended: a render-time "fake slice" with one injected geometry-shader stage.** The victim's
  own draws, in every pass, are drawn with a pipeline variant: the game's VS and PS unchanged, plus a
  mod geometry shader (GS). The GS emits each triangle twice:
  - the **lower copy** as it is, with `SV_ClipDistance0` keeping what is below the cut plane;
  - the **upper copy** moved by the rigid transform `T(t)`, keeping what was above the plane.

  One draw, one pose, no spawned object, no mesh copied. The clip is exact along any plane, so it is
  not limited to the joint seams. Caps come from a second variant: the same GS, front faces culled,
  and a small mod PS that paints the back faces seen through the cut as flesh, at the plane's depth.
- **Motion:** the lower half is the game's death (or the mod's corpse ragdoll). The upper half is the
  same animated pose plus `T(t)`: it slides along the cut plane with the swing, falls, tumbles and
  lands, on the world clock, so Mushin's x0.1 slows it.
- **Rejected for now:**
  - Real CPU splitting of the skinned mesh (section 1c). The meshes are GPU-resident and drawn by
    the GPU-driven path, so it would mean re-implementing the game's renderer for one mesh.
  - A pose-only split at a joint seam (section 1d). The skin stretches across the seam and the cut
    is horizontal.
- **The hard parts are not the GS.** These are not known yet:
  1. Which D3D12 draws are the victim's. The engine knows the owner per draw record (sites A/B);
     D3D12 does not.
  2. Getting the GS's constants (plane, `T`, each view's matrix) to the GPU without breaking the
     game's root signatures.
  3. Building the variant pipelines without a hitch (the headset frame rate is never lowered).

  Stage 0 is a read-only trace that answers all three.
- **Triggers** (all through the existing `dismember::NoteHit` path):
  - any killing Mushin strike or Mushin-focus kill (power 0.8 or more, not a thrust);
  - a killing real hit with both hands on the hilt, the tip at 2500 cm/s or more over 120 cm
    (`HeavySwing.h` `kTwoHandSpeed`/`kTwoHandSweep`) and DamagePower 1.0 or more;
  - the torso only (pelvis to collar). The neck stays with decapitation, the limbs with the rows.

## 0. What the mod already has

| Need | Exists | Where |
|---|---|---|
| The blade's plane at the hit | ✅ the blade (hilt to tip) and its motion at the contact; `across` is already the angle between a limb and this plane | `dismember::Blow`, `Dismember.h` |
| Grip, speed, power | ✅ both hands (`two-hand:` lines), tip speed in cm/s, DamagePower with the two-hand gain (`kTwoHandGain 1.15`) and heavy | `RealHit.cpp`, `HeavySwing.h`, `DamagePower.h` |
| Mushin's kills as cuts | ✅ the own dash hit goes to `ToDismember` as a cut along the dash at 3000 cm/s or the tip's speed | MUSHIN.md "The strike's kill effects" |
| His joints by name | ✅ `c_head`, `c_neck*`, spine by hash; `[person+0x278]+0x40` is his pose job | `Dismember.h`, LIVE-RAGDOLL.md |
| Writing his pose after animation | ✅ `+0xB2E6AC` (`OnModelPoseDone`), model space, every job, corpses included [live, LIVE-RAGDOLL.md] | `CameraProbe.cpp`, `RagdollDrive.h Clock` |
| A corpse ragdoll | ✅ the mod's XPBD ragdoll, 14 bodies, corpse-only (built, untested in the headset) | `Ragdoll.h`, LIVE-RAGDOLL.md |
| His draws, by owner, per pass, at the engine level | ✅ mid hooks on the two skinned draw-record loops (A `+0x647341`, B `+0xAAFC74`): record `+0x10` binding (owner `+0x68`), `+0x18` part, `+0x40` world matrix; the pass from the draw list's camera against the main camera, kind 1 = shadow. **Used today to skip** another person's main-view draws (BodyView) | `HeadwearGame.cpp` `Decide`/`OtherBody` [static, screen for Jin] |
| The skin palette binder | ✅ `+0xAAD940` (context, renderer, binding, extra, part, mesh, moving, origin): writes a 0x94-byte per-draw constant block with the palette's offset and stores it at context `+0x22B0`/`+0x2390`; two callers | HEADWEAR.md [static] |
| D3D12 command-list hooks | ⚠️ read-only, and only with `draw_trace.txt` (`DrawTrace.cpp`); `Probe.cpp`'s `HookList` is off for cost | `src/platform/DrawTrace.*` |
| The game's depth for mod meshes | ✅ reverse-Z, near 10 cm (`game_depth.txt`, on) | `render/GameDepth.h` |
| Blood on a body at a point | ✅ Gash (`ADD_BLOOD_AT_POS_JOINT` spots along a cut), `SET_BLOOD_LEVEL` | `Gash.h`, `GashGame.cpp` |

### What the traces say about how characters reach D3D12 [trace]

- **The main pass:** about 550 draws a frame. Its depth target is 2560x1440 `D32_FLOAT_S8X24_UINT`
  and its single colour target is `R16G16B16A16_FLOAT`, which suggests a forward renderer with one
  HDR target.
- **The shadow cascades:** 3072x3072 `D32_FLOAT`, about 8 to 20 draws each.
- **Draw kinds,** per frame:
  - about 400 non-indexed `DrawInstanced` calls of 60 to 114 vertices;
  - about 120 `DrawIndexedInstanced`, mostly 6 indices (quads), plus groups of 1512, 1536 and
    24576;
  - about 10 `ExecuteIndirect` with a `DrawIndexed` signature (stride 20, `maxCount 1`, no root
    arguments in the signature);
  - about 19 `ExecuteIndirect` dispatches.
- **No draw matched** the head's index counts from the GLB. The likely reason is that character
  meshes go through `ExecuteIndirect` (counts in GPU memory) or are split differently
  (BODY-CULL-PLAN.md).
- **No D3D12 call in the skinned draw function:** site B's function `+0xAAE0C0` makes none. Its
  callees write into an engine state cache: for example, `+0x9A2450` compares floats into a block and
  sets a dirty byte `[+0x404]` [static]. So the engine has its own command layer between the draw
  record and the D3D12 call. It is **not known** whether that layer runs on the same thread right
  away. Stage 0 measures this.
- **Root signatures:** the game loads `D3D12SerializeRootSignature` by name. The string is in the
  exe; there is no import, because d3d12 is loaded at run time [static]. This means the game builds
  version 1.0 root signatures at run time. That points to a classic descriptor-table binding model,
  not SM 6.6 bindless [hypothesis].

## 1. Techniques, ranked for this engine and a mod

### (a) Render-time slicing: clip planes on the victim's own draws (recommended)

The "fake slice": the mesh is never cut. It is drawn so that what is on one side of a plane is
discarded, and a second copy shows the other side somewhere else. Many games do cuts this way. It is
also how CAD and medical viewers draw cross-sections (sources). Here it has to be injected into a
D3D12 game whose shaders we cannot recompile.

**Why a geometry shader.** D3D12 has no fixed-function user clip planes. The ways to get one into
the game's skinned draws are:

| Way | Needs | Verdict |
|---|---|---|
| Patch the game's VS to output `SV_ClipDistance` | Rewriting DXIL (LLVM bitcode) or DXBC, then re-signing | Too hard and fragile |
| Replace the PS with one that discards | Re-implementing the game's lighting PS | No |
| Stencil volumes of the half-space | Free stencil bits in the game's PSO, and a depth pre-pass order | Fragile: a forward renderer with its own stencil use; leaves depth ghosts |
| **Add a GS stage** to a copy of the game's PSO: same VS, same PS, same root signature, same states, plus our GS | The VS's output signature (read from its bytecode's signature part), our GS compiled to match it, and the PSO's description (captured when the game creates it) | **Chosen.** The game's shaders stay untouched. A GS may write `SV_ClipDistance` as the last stage before the rasteriser |

**What the GS does** (per triangle, `maxvertexcount 6`):

- `x = InvVP * SV_Position` is the world position. `VP` is the matrix of the view this draw is in.
- **Lower copy:** emit the three vertices unchanged, with `SV_ClipDistance0 = -dot(P, x)`. Only
  what is below the plane `P` is kept.
- **Upper copy:** emit the vertices at `VP * T * x`, with `SV_ClipDistance0 = +dot(P, x)`. The
  plane test uses the position **before** the move, so exactly what was above the plane is moved.
- **The other outputs** (normals, UVs, colours) pass through. A normal in world space would need
  `T`'s rotation. That matters for lighting on a tumbling half: which output is the normal shows
  in the signature's semantic names [hypothesis].
- **Motion vectors:** if the VS outputs a previous-frame position, the GS moves it by the previous
  frame's `T`. Otherwise the upscaler or TAA smears the moving half for a few frames.

**The plane sticks to the flesh.** At the cut, `P` is stored in the frame of the spine joint
nearest the contact (`P_local = J(t0)^-1 P`). Each job it is put back into the world from the pose
(`P(t) = J(t) P_local`). The cut then follows the body as his death animation bends it.

**The constants.** For each view: `VP`, `InvVP`, `P(t)`, `T(t)` and the previous frame's `T`, about
60 floats. Ways to get them to the GS:

1. **Append one root CBV to every graphics root signature the game creates (preferred).**
   - Hook `ID3D12Device::CreateRootSignature` at start-up, deserialize the blob
     (`D3D12CreateRootSignatureDeserializer`), add one root CBV at the **end** (2 DWORDs,
     visibility GS), and re-serialize.
   - The game's own parameter indices do not move, so its `SetGraphicsRoot*` calls and its command
     signatures stay valid.
   - A root signature already at the 64-DWORD limit is left alone, and its draws are never sliced
     (logged).
   - Then, before a victim's draw, one `SetGraphicsRootConstantBufferView(last, ourVA)` on that
     list. The constants live in a small upload ring of ours, one slot per (view, victim) per
     frame.
   - This must be in place before the game creates its root signatures, so it is a start-up hook
     (the loader's early init, as `drawtrace::HookDevice`).
2. **SM 6.6 `ResourceDescriptorHeap[i]`** only if the trace shows the game's root signatures carry
   `CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED`. Unlikely (version 1.0 serialize).
3. **Swapping the root signature per draw** means replaying every root argument. That needs full
   shadow tracking of the list. Rejected.

**Each view's matrix.**

- The main view: the mod sets the eye's camera itself (AER: one eye per frame; native stereo later:
  one entry per camera). The projection is known (GameDepth.h: reverse-Z, near 10 cm).
- The shadow cascades: each kind-1 camera's view-projection is **not found** yet [hypothesis: on
  the camera object next to `+0x660` kind and the projection fields `+0x664`/`+0x668`]. Until it is,
  the shadow pass draws the victim **whole** (the variant is used in the main view only). His shadow
  then lies whole under the halves for the effect's seconds: acceptable for stage 1, fixed in stage 3.

**Telling the victim's draws at the D3D12 level (the crux).** The engine knows the owner per draw
record (sites A/B: binding `+0x68`). D3D12 sees only addresses. In order of preference:

1. **The per-draw constant block's GPU address.**
   - The binder `+0xAAD940` writes his 0x94-byte block, which differs per person because it holds
     his palette offset, and stores its pointer at context `+0x22B0`/`+0x2390` [static].
   - If the block sits in an upload ring, its GPU address is the ring's base GPU address plus (CPU
     pointer minus the ring's CPU base).
   - The D3D12 hook on `SetGraphicsRootConstantBufferView` (or a descriptor table) sees that address
     bound before his draw, and marks the next draw or ExecuteIndirect on that list as his.
   - This does not depend on threads.
2. **A thread-local tag** set at site A/B (or the binder) and consumed by the next draw on the same
   thread. It works only if the engine's command layer emits D3D12 calls on the recording thread
   right away. The 18 threads recording lists in trace 2 make that plausible, but `+0x9A2450`'s
   state cache says the call may come later.
3. **An engine-level swap:** replace the record's material or pipeline with an engine pipeline object
   wrapping our variant. The most robust, and the most reverse engineering. Kept as the fallback.

Whichever works, the hide list's machinery is reused: BodyView keeps a small, lock-free list of
owners (the person and his model), refreshed every 100 ms. A "slice list" of at most 2 people uses
the same pattern.

**The variant pipelines.**

- Hook `CreateGraphicsPipelineState` and `CreatePipelineState` (stream). Also
  `ID3D12PipelineLibrary` if the trace shows it is used.
- Keep each PSO's description: shader bytecode pointers copied, and the input layout and root
  signature kept alive with AddRef.
- A variant is built on a **worker thread**, never in the draw hook. A PSO compile takes tens to
  hundreds of ms.
- **Warm-up:** when Mushin begins, or a two-handed grip starts in combat, build the variants for the
  character PSOs of the enemies near Jin (their PSOs, seen bound to their draws in the last frames).
  Mushin's slow motion leaves the time.
- If a variant is not ready at the cut, the slice waits up to the dismember's 1.5 s window. Otherwise
  it falls back to the plain dismember path, logged `slice: not ready`.
- **The GS bytecode:** stage 0 logs the character VS output signatures (the `OSG1`/`OSG5` part of
  the container, parsed by hand, no compiler needed). The GS is then compiled **offline** for each
  signature seen and shipped as bytecode in the DLL. That is the mod's own code, not game data.
- An unknown signature is never sliced (logged). DXIL against DXBC must match the game's container
  (stage 0 logs it). Both can be built offline.

### (b) Caps for the cut faces

| Cap | How | Verdict |
|---|---|---|
| **Back-face cap at the plane's depth (recommended)** | A second variant per PSO: our GS (same clips), front faces culled, and **our PS**. It outputs a flesh colour (with a few darker bands from a world-space noise), and `SV_Depth` = where the view ray meets the cut plane (`InvVP`, the plane), so the cap is flat and lies exactly in the cut, not deep inside the body. Through the cut the player sees the inner side of the back faces; that is exactly the cut's outline, for a closed mesh. The PS writes every render target of the game's PSO with matching formats (the HDR colour plus whatever the trace shows) | Good look, no geometry. Open meshes (cloth layers, single-sided armour) cap only where they are closed; their inside shows, which reads as armour |
| Stencil capping (classic: back faces increment, front faces decrement, a plane quad where non-zero) | Free stencil bits, and our own quad drawn in the game's pass | The game's stencil use is unknown; the back-face cap needs no stencil. Fallback |
| The game's own stump groups | Show `*_neck_stump_grp` (`+0x5875A0`) | Neck only (DECAPITATION.md b0). No torso stumps exist |
| The mod's own overlay mesh after the frame (GadgetMesh with game depth) | A flat disc in the plane, clipped by the game's depth | Not clipped to his outline, and wrong under fog and the upscaler. No |

**Blood:**

- `SET_BLOOD_LEVEL(person, 1, x)` (built).
- Gash spots along the cut line on both halves (`ADD_BLOOD_AT_POS_JOINT` at the joints either side
  of the plane, built for gashes).
- A spray of the mod's own particles from the cut. The Sparks renderer can draw red streaks with the
  game's depth.

Everything follows the game's Blood option, as dismember.txt does. With the option off: no slice,
as no dismember.

### (c) Real CPU mesh splitting (rejected)

A real slicer:

1. snapshots the skinned vertices at the cut;
2. splits every triangle the plane crosses (new vertices, interpolated weights and UVs);
3. triangulates the cap polygon;
4. builds two new meshes;
5. gives each a skeleton or a rigid body.

That is what the public skinned-mesh slicers do (sources). For this game, in a mod:

- **The data is on the GPU.** Vertex and index buffers are default-heap resources, drawn partly
  through `ExecuteIndirect` with counts in GPU memory [trace]. Reading them back means mapping GPU
  addresses to resources, copying, and waiting frames. The vertex format is unknown.
- **The cost.** Torso meshes are tens of thousands of indices: the head alone is 82,452 at LOD 1536
  (trace header). Skinning, splitting and capping on the CPU is a few ms on a worker, but the result
  must be drawn.
- **Drawing it** needs the game's PSO, root signature, every binding (lighting, shadows, materials),
  inserted into the right passes. That is re-implementing the game's draw of one character. Or the
  mod draws the pieces itself after the frame, which gives the wrong lighting and fog and no
  shadow.
- **Crash risk:** game resources referenced across frames while the game streams LODs and frees
  corpses.

It is only worth it if a cut piece must outlive the body as its own object, and it never needs to.

### (d) The motion of the halves

**The lower half:** what the body does anyway, which is the game's death animation (there is no game
ragdoll, RAGDOLL.md), or the mod's corpse ragdoll when it is on. Nothing is written for it.

**The upper half:** `T(t)`, a rigid transform on top of the shared pose:

- **Start:** at the cut, with velocity `push` × the blade's speed **projected onto the cut plane**,
  so it slides along the cut, the look of a clean cut.
  - At most `push_most` (DISMEMBER's 0.3 and 900 cm/s), plus `apart` (60 cm/s) along the plane's
    normal, away from the lower half, plus `lift` (100 cm/s).
  - A spin about `normal × motion` of 90 to 180 deg/s, by speed.
- **Flight:** gravity on the world clock (`RagdollDrive.h Clock`), so Mushin's x0.1 shows the slide
  for seconds.
- **Ground:** each job, the lowest of the upper half's joints (chest, shoulders, head, hands) after
  `T` is tested against the ground under it (the mod's GroundRay). `T` is raised so nothing goes
  under, then the spin and slide are damped to rest within about 0.6 s.
- **The pose under it keeps animating** (his arms fall with the death). If the death animation also
  throws the whole body down, the ground test keeps the upper half on the ground. Its tilt may look
  doubled; stage 2 compares this with freezing the upper chain's pose (a pose write above the cut
  joint, holding the joints' matrices from the cut relative to the cut joint).
- **Bounded:** the separation stays within `fly_most` (120 cm). The game culls the victim by his
  bounds, so a half far outside them would vanish when the body leaves the screen; the copy is only
  drawn when he is.
- **Physics:** nothing is spawned and no collider changes. His game colliders stay where the body is,
  and the upper half has none, so arrows and the blade pass through it. Corpses are not hit targets
  anyway.

**The pose-only alternative (rejected):** split the ragdoll or pose at the joint seam nearest the
plane, and move the chain above it.

- The vertices weighted across the seam stretch like taffy.
- The cut is wherever the seam is, not the blade's line.
- Clipping the stretched band with two planes (one on each half) discards the geometry above a
  diagonal plane that is skinned below the seam. That leaves a wedge missing from the upper half.
- It is only useful as a quick visual test of `T`'s motion, with no render work.

## 2. What breaks, and the answers

| Risk | Answer |
|---|---|
| **Shadows** | The variant is used in every pass the victim's draws are in, with each view's matrix, so the shadow is cut too. Until the shadow cameras' matrices are found, the main view only, and his shadow stays whole for the seconds of the effect (stage 3 fixes it) |
| **LOD** | Plane-based, so any LOD works the same; no per-LOD data. A LOD switch mid-flight is invisible because the plane and `T` are the same |
| **Culling** | The copy is drawn only when the body's bounds pass. `fly_most` 120 cm keeps the half near them. GPU-driven (`ExecuteIndirect`) culling uses the same bounds [hypothesis] |
| **Armour, cloth, hair, helmet** | Every draw whose binding owner is him **or his model** (BodyView's pair) gets the variant, so every layer is cut by the same plane. Attached props on their own bindings (a straw hat, a quiver, his sword) are other owners: listed by the person's attachment children (DISMEMBER's walk over `person+0x2C8`) and either cut too or left on the lower half. The game moves its own attachments only for its pieces |
| **Both eyes** | AER: one eye per frame. `P(t)` and `T(t)` come from the world clock, and only `VP` differs per eye, so both eyes see the same cut in the same place. Native stereo (two cameras in one frame) needs one constant slot per camera: the ring is keyed by camera |
| **Frame rate** (never lower the headset rate) | A GS on one or two characters' draws for a few seconds: about 2x their triangles, well under a millisecond on the GPUs this runs on [hypothesis, stage 1 measures `slice: gpu`]. The hook cost: a `SetGraphicsRootConstantBufferView` and a PSO swap on his draws only. Every other draw pays one lock-free list check in the draw hook. PSO compiles happen **only** on a worker, warmed early; a cut never waits on a compile in the draw path. At most 2 sliced bodies (`max`) |
| **Upscaler and TAA** | The moving half's motion vectors (section 1a). Without them, a few frames of smear on the half |
| **The game's hooks layered over D3D12** (the mod's own, SL/DLSS interposer, AMD FidelityFX, overlays) | The device and list hooks sit where DrawTrace's already do. The root-signature append is the only global change: behind `slice.txt`, read at start-up. Without the file the game's root signatures are never touched |
| **Crashes** | Nothing is spawned or freed; no game object is built (the SPAWN-NEVER-APPEARS lesson: partial spawns skip bookkeeping and crash later). The slice is a per-person entry, dropped when his job stops matching `[person+0x278]+0x40`, when he leaves the list, on a load or fast travel, or after `time` (default: until the corpse despawns, at most 60 s). Every read in a hook is SEH-wrapped (as `HeadwearGame.cpp`). The first fault turns slicing off until restart, logged |
| **The game's own dismember on the same body** | A sliced body takes no row cut: the slice wins for the torso, and a neck or limb cut keeps its own path. The game's finisher pairs are never sliced (`finisher keep`: the game owns the body) |

## 3. Triggers

**The cut's plane:**

- `n = normalize(blade × motion)` at the contact, through the contact point. `blade` is hilt to tip
  and `motion` is the tip's velocity (already computed for `across`).
- A thrust (motion along the blade) has no plane: it is never sliced (the existing thrust test).

**Where on him:** the torso. Both are needed:

- the plane crosses his spine chain between the pelvis and the collar (by his joints, as the neck
  test);
- the contact is not the neck (14 cm of the neck line) and not a limb bone. Those keep their own
  systems.

The angle between the spine's axis and the plane must be `across` (30 deg) or more. A cut almost
along the spine would split him lengthways: an MGR-style vertical halving, left for later
(`vertical on`).

**When:**

| Trigger | Rule | From the logs [live] |
|---|---|---|
| **Mushin** | Any killing Mushin strike (the own dash hit: a cut along the dash at 3000 cm/s or faster) or any killing real hit in the focus; power ≥ `mushin_power` (0.8); the plane from the blade at the contact, or for the dash, the dash and the blade | 10 Mushin strike probe lines: 9 killed, power median 1.10 (0.42 to 1.22) |
| **Two hands** | A killing real hit with both hands on the hilt (`two-hand:` grip), the tip at `speed` (2500 cm/s) or more over 120 cm, i.e. HeavySwing's two-handed heavy; DamagePower ≥ `power` (1.0) | 137 real-hit speeds: median 1635, p75 2739, p90 3458, max 4898 cm/s. Two-handed heavies logged 2558 to 3937 cm/s, one-handed heavies 4003+. Killing real hits had power median 0.97 (0.42 to 1.32). So 2500 cm/s with power 1.0 is roughly the top quarter of swings: a deliberate big two-handed cut |
| **Never** | One-handed swings, whatever the speed (the owner's "2 handed"); the Iai Flash, the challenge chain-slash (until asked); thrusts; the game's finishers | |

**Who:**

- **Never:**
  - Jin, allies, horses, Kage-Kubi's target;
  - bosses, duels and named story enemies (EliteBoss.h, as HeadLaunch);
  - anyone in a pair move;
  - anyone when the game's Blood option is off.
- **Brutes:** `skip_brutes on` by default, as decapitation (the owner excluded them there). Their
  armour is thick and their meshes are unseen.
- **Animals:** off in stage 1 (other rigs; the spine test needs their joint names, HIT-REACTIONS'
  animal table).

**Rate:**

- `max` 2 sliced bodies at once;
- `gap` 400 ms between slices;
- in a Mushin chain, every strike may slice, up to `max`. The oldest slice is kept as it is, and
  the next cut falls back to the plain dismember.

## 4. `slice.txt` (proposed; stage 1's words as built are in "Stage 1")

A new switch file, registered in `src/launcher/LauncherCore.h` and `tools/uninstall.ps1`
(launcher_selftest). It is separate from dismember.txt because it changes start-up hooks.

| Word | Default | What |
|---|---|---|
| `off` / `probe` / `on` | stage-dependent (`probe` in stage 0) | nothing / the read-only trace and logs / slicing |
| `fixed` | | stage 1: a fixed plane at his death (horizontal, through his chest joint), no trigger rules |
| `mushin on\|off` | on | Mushin kills slice |
| `two_hand on\|off` | on | two-handed heavy kills slice |
| `speed <cm/s>` | 2500 | the least tip speed for a two-handed slice |
| `power <x>` | 1.0 | the least DamagePower power, two hands |
| `mushin_power <x>` | 0.8 | the least power in Mushin |
| `across <deg>` | 30 | the least angle between the spine and the plane |
| `push <x>`, `push_most <cm/s>`, `apart <cm/s>`, `lift <cm/s>` | 0.3, 900, 60, 100 | the upper half's start |
| `spin <deg/s>` | 120 | its tumble |
| `fly_most <cm>` | 120 | its farthest from the body |
| `cap on\|off` | on | the flesh cap |
| `shadow on\|off` | on once the shadow matrices are found | cut his shadow too |
| `max <n>`, `gap <ms>` | 2, 400 | the rate |
| `skip_brutes on\|off` | on | |

## 5. Staged plan

| Stage | What | Effort | Selftests | Log lines to verify live |
|---|---|---|---|---|
| **0** | **Read-only probe** (`slice.txt probe`). Extend DrawTrace to record:<br>• the root arguments (`SetGraphicsRootConstantBufferView`/`ShaderResourceView`/`DescriptorTable` with GPU addresses), as BODY-CULL-PLAN b2 step 2 already plans;<br>• the PSO bound to each draw, and the root signature's flags and size.<br>Log, without changing a call:<br>• every PSO's VS output signature (`OSG1`/`OSG5`) and container kind (DXIL/DXBC);<br>• for one marked enemy: his binder calls' constant-block pointers, the GPU address they map to, and whether a D3D12 draw on the same list follows with that address bound, or on the same thread right after site A/B;<br>• which passes (depth targets) his draws are in;<br>• whether `CreatePipelineState`/pipeline libraries are used. | 1 day + one bout | `drawtrace_format` checks for the new record kinds; a pure signature parser (`slice_selftest`) | `slice probe: his draws: N in the main pass, N shadow; tagged by constant address N of N (thread N of N); PSOs P (VS signature S: 7 outputs SV_Position TEXCOORD0..5, DXIL); root signature R: 41 of 64 DWORDs, flags F` |
| **1** | **The smallest proof.** `slice.txt fixed`: at a killed enemy's death, a fixed horizontal plane through his chest joint.<br>• The root-CBV append at start-up.<br>• The variant built on a worker (warmed at his first hit).<br>• His main-view draws drawn with the variant, **lower copy only** (the upper half simply gone).<br>• Logged: GPU time of his draws, frame time.<br>No caps, no motion, no shadow. | 2 to 3 days | `slice_selftest`: plane math (world, joint frame), the GS's clip sign (a CPU mirror of the GS), constant packing, the list of owners, the root-signature append (parse and serialize a sample blob, the 64-DWORD refusal) | `slice: X sliced (fixed plane at chest joint J, 142 cm): 31 of 31 draws variant (0 refused: ...), variants ready in 84 ms (worker)`; `slice: gpu +0.12 ms, frame 11.1 ms (90 Hz held)`; refusals `slice: X not sliced: <no variant \| unknown VS signature \| root signature full \| not tagged>` |
| **2** | **The moving halves.** The GS's upper copy with `T(t)`; the plane in the cut joint's frame; the world clock; the ground test; `fly_most`; motion vectors | 2 days | the flight on the world clock (slow motion, pause), ground contact, the bound, the stuck plane under a moving joint | `slice: X upper half flies: v (x,y,z) cm/s along the cut, spin S deg/s; lands at D cm after T ms` |
| **3** | **Caps, blood, shadows.** The back-face cap variant with plane depth; gash spots along the cut on both halves; the mod's spray; the shadow cameras' matrices (RE) and the variant in shadow passes | 2 to 3 days | cap depth math against GameDepth.h (reverse-Z), the ray-plane depth | `slice: X capped (N draws), blood: N spots; shadow: cascades 0-3 cut` |
| **4** | **The triggers** (section 3) through `dismember::NoteHit`: Mushin and two-handed rules, the plane from the blade, the torso test, exclusions, the rate | 1 day | the rules (`slice_selftest`), against hits replayed from today's logs | `slice: swing N (both hands, 2840 cm/s, power 1.12) cuts X across the torso at 31 deg to his spine: sliced`; `slice: not sliced: one hand \| 2210 cm/s < 2500 \| the neck (decapitation) \| a brute` |
| 5 | Later, if asked: the vertical halving, brutes, animals per rig, a cut that does not kill (a wound only) | | | |

**Stage 1's first live run.**

1. Put `slice.txt` with `fixed` in the game folder. Start from the launcher and record the bout.
2. Kill a swordsman with any hit.
3. Look for:
   - his body above the chest gone from both eyes;
   - his shadow whole (expected in stage 1);
   - no flicker when he changes LOD;
   - the frame rate held.
4. Read the stage-1 lines.

**Stop rule:** if stage 0 shows neither the constant address nor the thread tags the victim's D3D12
draws, stop before stage 1. The engine-level swap (1a, way 3) is then a separate research task.

## Stage 0 results (to fill live)

**Built (2026-12-11, untested in the game):** `slice.txt` (no word, or `probe`) turns on a
read-only probe. Nothing on screen changes: every hook calls the original with the same arguments.

- `src/platform/SliceProbe.{h,cpp}` holds the probe. `src/render/Slice.h` is its pure part:
  the container, signature and RTS0 parsers, the matrix test and the verdict, checked by
  `slice_selftest`.
- The draw trace's command-list hooks (`DrawTrace.cpp`) now also cover the graphics root
  arguments: `SetGraphicsRootSignature`, `DescriptorTable`, `32BitConstant(s)` and root
  `CBV`/`SRV`/`UAV`. They go in for `slice.txt` as well as for `draw_trace.txt`.
- A trace saved with both files has `ROOTSIG`, `ROOT[p] CBV ...` and `SLICE his next draw: ...`
  lines. Its header lists the root signature shapes and the VS output signatures.
- Device hooks: `CreateRootSignature` (slot 16), `CreateGraphicsPipelineState` (10),
  `CreatePipelineLibrary` (44) with the library's `LoadGraphicsPipeline`/`LoadPipeline`, and
  `CreatePipelineState` (47, the stream, walked subobject by subobject).
- The engine side:
  - sites A/B (every record, one owner read);
  - the palette binder `+0xAAD940`, which reads context `+0x22B0`/`+0x2390` before and after the
    original;
  - `dismember::NoteHit` for the last hit.
- Probe.cpp's upload-buffer tracking hands each persistently mapped upload buffer to the probe,
  to turn the block's CPU pointer into a GPU address.
- **The marked enemy** is the one Jin hit in the last 15 s, else the nearest living enemy within
  15 m (`AllFoesNear`). His draws are those whose binding owner (`+0x68`) is the person or his model
  (`person+0x2E8`).
- **Throttled:** a summary every 2 s, totals every 10 s when they change, at most 2000 lines.
- **Safe:** every game or upload-memory read is SEH-guarded. The first fault logs
  `slice probe: OFF until restart: a guarded read faulted in <where>` and the probe stops.
  The render threads never lock or log.

**One bout to run it:**

1. Put `slice.txt` (empty, or the word `probe`) in the game folder. Start from the launcher and
   record the bout.
2. Find a group of swordsmen in daylight, so that shadows are drawn.
3. Stand about 5 m from one, looking at him and his shadow, for about 10 s. He is the nearest, so
   he is marked.
4. Hit him once without killing him. He is now marked as "the one Jin last hit" for 15 s. Keep
   looking at him for 10 s more.
5. Kill him. Quit.
6. For a raw trace as well, put `draw_trace.txt` in the folder and save it again while looking at
   him. That writes `draw_trace_<n>.log` with the `SLICE` lines.
7. Read the `slice probe:` lines in `tsushimavr*.log`.

**The lines that settle each hypothesis:**

| # | Hypothesis | The line | Settled when |
|---|---|---|---|
| 1 | One enemy's D3D12 draws can be told apart | `slice probe: H1 (2 s) his records N (followed by a D3D12 draw on the same thread: N), binder N (blocks in an upload buffer N, not N); binds at his block: exact N, inside N; his D3D12 draws: by address N (same thread as his record N), by tag N, both N; passes: main N, shadow N, other N; verdict: ...` | Several 2-s windows with `his records` > 0 agree on the `verdict:`. **By the constant address:** `by address` is about `his records` and `exact` > 0. **By the thread tag:** `followed by a D3D12 draw on the same thread` is about `his records`, and `both` is about `by tag`. If no window says YES, the stop rule applies: `NO: neither ... (stop rule)` |
| 1 | ...and why, if not | `slice probe: H1 his last block: context +0x22B0 -> cpu 0x... (mapped\|private, protect 0x..., write-combined: an upload heap) -> gpu 0x... ; its buffer gpu 0x... size N is bound by root CBV N times (params 0x...), root SRV N (0x...), root UAV N; his block bound at params 0x...` | `blocks in an upload buffer 0` with `write-combined` means the buffer was made by a call the mod does not track (`CreateCommittedResource1/2/3`): add those hooks. `private` (not write-combined) means the block is engine memory that is copied later. The address way is then out, and the tag way is the test. `root CBV 0` with SRV binds means the ring is bound as a buffer view (an SRV) and his block is indexed inside it |
| 1 | Which passes, and how he is drawn | `slice probe: H1 his owner word matched the person N, his model N; engine passes: main N, shadow N, other N; his D3D12 draws by call: Draw N, DrawIndexed N, ExecuteIndirect N; by depth target: 2560x1440 D32_FLOAT_S8X24_UINT (main) N, 3072x3072 D32_FLOAT (shadow) N` | The depth targets name the passes his draws are in. `ExecuteIndirect` > 0 means the GPU-driven path (counts in GPU memory) |
| 2 | One root CBV can be appended | `slice probe: H2 root signatures: N made, N parsed (v1.0 a, v1.1 b, v1.2 c), most M of 64 DWORDs, one more root CBV fits in X, GS denied in Y, heap directly indexed in Z; ...` and, for his own, `slice probe: H2/H4 his PSO 0x... (...): root signature 0x... (v1.x, ... K of 64 DWORDs, ... flags F; one more root CBV fits)` | `fits` on every one of his root signatures. `noGS` in his flags means the append must also clear `DENY_GEOMETRY_SHADER_ROOT_ACCESS`. A `HEAPIDX` count over 0 means SM 6.6 bindless is in use (way 2) |
| 3 | The shadow cameras' matrices | `slice probe: H3 engine camera (kind 1, shadow, his records N) 0x...: K matrices in its first 2048 bytes`, then `slice probe: H3   +0xOFF orthographic (projection or view-projection) [...]`. From D3D12: `slice probe: H3 his shadow-pass draw (3072x3072): root CBV param p 0x...: K matrices ...` | An orthographic matrix at the same offset in every kind-1 camera (or in the same root CBV of his shadow draws), whose values change with the cascade, is the cascade's view-projection. `0 matrices` everywhere leaves H3 open: his shadow stays whole in stage 1, as planned |
| 4 | The VS output layouts, DXIL or DXBC | `slice probe: H4 VS #k: vs_6_0 DXIL, OSG1 7 outputs: SV_Position0 xyzw r0, ...`. His PSO lines name the `VS #k` they use. The totals say `VS DXIL a, DXBC b` | Each of his PSOs maps to a VS line with `SV_Position` and a known container. `(NO SV_Position)` or `with a GS > 0` on his PSOs means stage 1 needs another plan |

**Start-up lines to check first:**

- `slice probe: ON (slice.txt, ...)`
- `draw trace: command-list hooks will be installed for slice.txt's probe`
- `slice probe: device hooks: CreateRootSignature yes, CreateGraphicsPipelineState yes, ...`
- `draw trace: command list vtable ... hooked (26 of 26 slots, ...)` (25 without List7)
- `headwear: the probe's hook on the palette binder (+0xAAD940) made`
- `slice probe: marked 0x... (model 0x...), the nearest living enemy, N cm away`

**Results:** _(to fill from the first bout: the date, the log file, and the lines quoted for 1 to 4)_

## Stage 1 (built 2026-12-11, untested in the game)

The owner: "extend dismemberment to cut meshes and split them when in Mushin and when swinging
hard enough two-handed." Stage 1 is the gate, the plane and the render path, built so that stage
0's findings plug in. **The visual part is off by default** (`visual on` turns it on) until the
probe has confirmed which draws are his. Without `visual on`, nothing on screen changes.

### What is built

| Part | Where | Tested offline |
|---|---|---|
| slice.txt's words (`on`, `fixed`, `visual on`, the gate's numbers, `tell`) | `render/SliceCut.h` `ParseConfig` | slice_selftest |
| **The plane:** `n = blade x motion` through the contact, `n.z >= 0`, so "above" is the head's side; `fixed`: level, `height` (120) cm above his feet | `FromBlade`, `Level` | slice_selftest |
| **The gate** (section 3): a kill; not an ally, horse, animal, Kage-Kubi's target, boss, or brute (`skip_brutes`); **Mushin** (power >= `mushin_power` 0.8, any grip) or **two hands** (HeavySwing's latch for this stroke, peak >= `speed` 2500 cm/s, sweep >= `sweep` 120 cm, DamagePower >= `power` 1.0); not a thrust; the contact on the torso (`torso_low` 80 to `torso_high` 150 cm above his feet: above is decapitation's); the plane >= `across` (30 deg) to his spine (world up at the hit) | `Judge` | slice_selftest, against the doc's numbers |
| The rate: one cut at a time (only the marked enemy's draws are told apart), `gap` 400 ms, `time` 20 s | `Admit`, SliceProbe.cpp | slice_selftest |
| **The clip-space plane:** the main camera's absolute view-projection (`+0x240`, SyncStereo.h) inverted, `VP^-1 P`: the GS needs no matrix, only 4 floats, and its `SV_ClipDistance` is exact (linear in clip space) | `ClipPlane` | slice_selftest (200 points: the GS's distance is the world one, negated); slice_gs_selftest (drawn) |
| **The GS's HLSL** from the game VS's output signature (the probe's parser): the same names, indices, types and widths in register order, so the compiler packs them into the same registers; plus `SV_ClipDistance0 = -dot(plane, SV_Position)` | `GsSource`, `GsRefusal` | slice_gs_selftest: a packed VS (shared registers, a `uint`, the position not first): the GS's input signature equals the VS's outputs register for register, **fxc (DXBC) and dxc (DXIL)** |
| **The root constants:** 4 DWORDs appended LAST to every root signature the game makes (b0, space 7401, GS visibility; deny-GS cleared), through the runtime's deserializer and serializer; refused when full (60 DWORDs or more), local, v1.2, or the space is taken | `SliceVariant.cpp` `AppendCutConstants`, `PlanAppend` | slice_gs_selftest: v1.0 and v1.1, the device takes it, not appended twice |
| **Captures:** every graphics pipeline the game makes is copied (shaders shared by content, input layout, root signature held) when its VS can take the GS (no GS or tessellation already, triangles, no clip distances), from `CreateGraphicsPipelineState`, pipeline streams (turned into a graphics description) and pipeline libraries | `CaptureGraphics`, `CaptureStream` | slice_gs_selftest (both ways, lines refused) |
| **Variants** on a worker thread: the captured pipeline plus the GS. Queued for the **marked** enemy's pipelines (his draws' PSOs) every 250 ms, so they are warm before the kill. Without `visual on` the GS is a **link test** (no constants, clips nothing) on the game's own root signature: it proves the game's VS, the GS and the game's PS make a pipeline, and is never drawn. DXBC: fxc `gs_5_1`. DXIL: dxc `gs_6_0` when `dxcompiler.dll` and `dxil.dll` are in the game folder; otherwise the GS's HLSL is written as `slice_gs_<signature>.hlsl` for an offline build | `CompileGs`, `BuildVariant`, SliceProbe.cpp `BuildOne` | slice_gs_selftest: built and drawn on WARP |
| **The draw:** during a cut, his main-pass draws (told apart by `tell`: the constant address by default, stage 0's way 1) whose root signature has the constants and whose PSO has a ready variant: the variant and the 4 constants are set through the originals, the draw runs, the game's PSO is put back | DrawTrace.cpp `SwapIn`/`SwapOut`, SliceProbe.cpp `CutDraw` | slice_gs_selftest: a wall drawn whole by the game's pipeline and the link test; a level cut keeps only the lower part; a slanted cut from a blade follows the blade |
| The kill's hook | RealHit.cpp `ToDismember`: one call, `sliceprobe::NoteBlow(blow, two hands this stroke, peak, sweep)` (the Blow does not carry the grip) | |

Not in stage 1, as planned: the upper half (gone, not moving), caps, blood along the cut, the
shadow (his shadow stays whole), the plane stuck to his spine joint (stage 1's plane stays where
it was in the world while he falls), more than one cut at a time.

Known limits to watch in the headset:

- **The eye's matrix is read when his draw is recorded.** With AER (one eye a frame) a list
  recorded after the camera moved to the next eye would use the other eye's matrix: the cut line
  then sits up to the eye distance (about 6 cm) off in one eye. If that shows, the fix is the
  view matrix from his draw's own constants (H3's root CBV scan).
- **The game's Blood option** is not read here (dismember.txt honours it). Stage 4 adds it.
- One `ExecuteIndirect` may draw more than him. Then the others are cut too (H1's call kinds say).
- A root signature the game makes from a whole shader (its RTS0) is left as it is (counted as
  refused on the captures line). A VS with a root signature inside (`(RTS0 inside)` on its H4
  line) whose pipeline is given an appended root signature relies on the description's root
  signature winning over the embedded one [hypothesis]: run the first `visual on` bout with that
  in mind (the game's own pipeline creation would fail).
- A pipeline or root signature freed and made again at the same address drops its old variant or
  constants entry first, so a stale variant is never drawn.

### slice.txt

| Word | Default | What |
|---|---|---|
| (none) / `probe` | probe | stage 0 only |
| `on` | | the probe, plus the gate on every kill (logged), the captures and his variants (a link test unless `visual on`) |
| `fixed` | | `on`, and every kill (not allies, bosses...) cuts at a level plane `height` cm above his feet: the smallest visual proof |
| `visual on\|off` | **off** | draw the cut. Read at start: it changes every root signature the game makes |
| `mushin on\|off`, `two_hand on\|off` | on, on | the two triggers |
| `speed`, `sweep`, `power`, `mushin_power`, `across` | 2500, 120, 1.0, 0.8, 30 | the gate (section 3) |
| `torso_low`, `torso_high` | 80, 150 | cm above his feet: the torso |
| `height` | 120 | `fixed`'s plane, cm above his feet |
| `time` | 20 | s a cut lasts; then he is drawn whole again |
| `gap` | 400 | ms between cuts |
| `skip_brutes on\|off` | on | |
| `tell address\|tag\|either` | address | how his D3D12 draws are told apart; set it from the H1 verdict |

### The test bout

Put `slice.txt` with the one word `on` in the game folder (visual stays off: nothing on screen
changes). Start from the launcher, record the bout.

1. Stand about 5 m from a swordsman for 10 s (he is the nearest, so he is marked).
2. Hit him once without killing him. Keep looking at him for 10 s.
3. Enter Mushin and kill him with it. Wait 25 s. Quit.

What the log will show, in order:

| When | Line | It means |
|---|---|---|
| start | `slice probe: ON (slice.txt, stage 0 ...); nothing on screen changes` and `slice: stage 1 on (visual off): the gate's kills only; two hands on >= 2500 cm/s ...` | the file was read as `on` |
| start | `slice probe: device hooks: CreateRootSignature yes, CreateGraphicsPipelineState yes, ...` | captures can happen |
| every 10 s | `slice: captures: N pipelines kept (...), M refused (<reason> n, ...), 0 faulted; root signatures with the cut's constants: none (visual off: the game's own); variants: queued q, ready r, refused x` | how many of the game's pipelines could take the GS, and why the rest cannot (for example `a GS or tessellation already`, `not triangles`, `no SV_Position`) |
| step 1 | `slice probe: marked 0x... (model 0x...), the nearest living enemy, N cm away`, then every 2 s the stage-0 `H1`/`H2/H4`/`H3` lines | stage 0's answers, as before |
| step 1, within a second of the mark | `slice: GS for VS signature XXXXXXXX (vs_6_x DXIL, OSG1 n outputs: ...): compiled in t ms (link test: visual off): dxc gs_6_0 (signed)` or `NOT compiled ...: DXIL: no dxcompiler.dll ... (written to slice_gs_XXXXXXXX_link.hlsl)` | whether the GS can be made for his VS here |
| step 1 | `slice: variant for PSO 0x... (VS signature XXXXXXXX, DXIL): LINKS (the game's VS and PS with the GS make a pipeline; not drawn: visual off) in t ms`, one per PSO of his (or `CreateGraphicsPipelineState failed (0x80070057)`, or `REFUSED: it was not captured when made`) | **the render path's crux:** his pipelines accept the GS. `t` is the compile time a cut must be warmed for |
| step 3 | `slice: swing N (Mushin's strike) kills 0x... (Swordsman), trigger Mushin: in Mushin, power 1.10, 3000 cm/s over ... cm, ..., at 118 cm above his feet, plane n (...) d ..., 52 deg to the spine: sliced -> WOULD cut (visual off: nothing drawn)`; or `: <why> -> not cut` (`the neck or head`, `along the spine`, `Mushin, power under mushin_power`...) | the gate, with every number it used |
| step 3, every 2 s for 20 s | `slice: 0x...'s cut (Mushin, 2.0 s): his draws N: cut 0, would cut (visual off) M; whole: other passes S, ...` | **M > 0**: his main-pass draws were found during the cut, so `visual on` would have cut M draws; S his shadow and other passes (whole in stage 1). `his draws 0 (none of his draws told apart)`: see H1's verdict, try `tell tag` |
| 20 s after | `slice: 0x...'s cut ends (its time is up): he is drawn whole again` | |

**Then:** if H1 says YES, his variants say LINKS and the cut says `would cut M` with M > 0, the
next bout is `fixed visual on` (any kill: his body above his chest gone in both eyes, his shadow
whole, the frame rate held), then `on visual on` for the Mushin and two-handed cuts. If the GS was
not compiled because the game is DXIL and there is no dxcompiler.dll, copy the Windows SDK's
`dxcompiler.dll` and `dxil.dll` into the game folder for the test (the shipped answer is the GS
compiled offline per signature from the written `.hlsl` and built into the DLL: the next task).
If the variants fail to build, the `CreateGraphicsPipelineState failed` code and the VS line say
whether the signature did not match.

## 6. Prior art (ideas only, clean room)

- **Metal Gear Rising: Revengeance, Blade Mode.** The player aims a free cutting plane and the game
  cuts enemies along it in real time. The first strike follows the on-screen line. The developers
  said cutting was hard to build because of memory, and that they limited how fast cuts may follow
  each other so as not to strain the system. That fits a rate limit like `gap` here.
  ([Wikipedia](https://en.wikipedia.org/wiki/Metal_Gear_Rising:_Revengeance),
  [Siliconera](https://www.siliconera.com/the-challenges-of-creating-metal-gear-risings-blade-mode/),
  [Softpedia](https://games.softpedia.com/blog/Metal-Gear-Rising-Revengeance-Cutting-Mechanics-Were-Hard-to-Implement-330508.shtml),
  [Kotaku](https://kotaku.com/metal-gear-rising-revengeance-tutorial-teaches-you-to-5927694))
- **Fruit Ninja-style slicing:** a swipe line becomes a plane, and the object becomes two halves
  with a flat flesh face that fly apart along the swipe. The halves only need to read as halves for
  a second.
- **Clip planes with caps** (cross-section rendering): the stencil capping method (back faces
  increment, front faces decrement, a cap plane where non-zero), and its limits (closed meshes only).
  ([SIGGRAPH 99 advanced OpenGL notes](https://ii.uni.wroc.pl/~anl/cgfiles/Sig99AdvOpenGLnotes/node21.html),
  [clipping-with-caps](https://github.com/daign/clipping-with-caps),
  [three.js discussion](https://discourse.threejs.org/t/clipping-plane-stencil-capping/74018),
  [BioDigital cross-section write-up](https://shrekshao.github.io/2016/08/27/BioDigital-Intern-Review-3-Cross-Section))
- **Real skinned-mesh slicing** in engines (a copy of the character mesh cut by a plane into two
  skinned meshes, each with its own skeleton or ragdoll). This shows the memory and duplication cost
  that 1c rejects.
  ([80.lv: real-time slicing and dismemberment in UE5](https://80.lv/articles/elevate-your-ue5-game-s-interactivity-with-real-time-slicing-dismemberment),
  [80.lv: dismemberment gore in Unity](https://80.lv/articles/creating-realistic-dismemberment-gore-effects-in-unity),
  [Unreal forum: slicing skeletal meshes](https://forums.unrealengine.com/t/testing-slice-and-cut-meshes-and-skeletal-meshes/92325?page=5),
  [GutBox devlog](https://luzemrik.itch.io/gutbox/devlog/475023/some-info-on-the-gore-tech))
- **VR melee games** (Blade & Sorcery, GORN, and similar) sever limbs on hard, well-aimed hits. At a
  high level, the same gates as here apply: speed, edge alignment, and a kill or a weak joint. No
  public technical detail of their cut was found, so nothing here is taken from them. Half-Life: Alyx
  has no blade slicing.

## Sources

Public pages are linked in section 6. Everything else is this repository's code and docs, the game
folder's logs and draw traces, and read-only disassembly of the installed exe (`+0xAAE0C0`'s calls,
`+0x9A2450`'s state cache, the exe's strings).
