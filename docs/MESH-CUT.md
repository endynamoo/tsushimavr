# Whole-body slicing: the geometry (`src/game/MeshCut.h`)

> **Status (2026-12-28):** 🧪 in the game since v0.4.1 ([MESH-SLICING.md](MESH-SLICING.md) "R2"), seen in the headset; the whole-body face of 2026-12-28 is not yet.
> The offline test is `mesh_cut_selftest` (made-up meshes; `--install` reads the player's own samurai, read only).

The owner: "It's time to start working complete mesh slicing ... allowing to bambo slice enemies into other
little meshes." This is the part that splits a skinned triangle body by the blade's plane, closes the cut, finds
the pieces, measures them, and does it again to each piece. How a piece is drawn and how it moves are other
files' work ([MESH-SLICING.md](MESH-SLICING.md) has the first research).

![A made-up man cut by five strokes and pushed apart](mesh-slicing/made-up-man.png)

*The self-test's made-up man after five strokes, pushed apart: skin, an open breastplate, lined sleeves, a skirt,
shin guards, hair cards. The rings on the cut faces are drawn from the caps' own edge distance.*

## Using it

```cpp
BuildBody(views, count, joints, options, &scratch, &body, &why);           // once a body
Cut(&body, pieceId, {point, normal}, palette, joints, options, &scratch, &report);   // each stroke
Extract(body, piece, mesh, &out);                                          // one piece's mesh alone
Drop(&body, pieceId);
```

- **Units:** metres, `posed = M * bind` with column vectors, `palette[j]` = pose x inverse(rest). Keep the pose
  near the origin if you can (subtract the body's own place): the sums are made about the plane's point, but a
  float palette at 5 km has already lost half a millimetre.
- **The caller decodes** the game's formats into float positions and weights, 16-bit joints and float lanes. Each
  lane says how a new vertex gets it: `Lerp` (UV, colour), `Direction` (normal, tangent), `Nearest` (a tangent's
  handedness). A mesh with clockwise faces says so.
- **Cloth joints:** a cloth simulation's own joints must be given as the skeleton's joint they hang from, or
  what follows them counts as a part of its own.
- **A body** keeps one vertex pool a mesh. Pools only grow, so a cut uploads the new vertices and the new pieces'
  indices. `body.capMesh` is one more pool, for the cut faces: normal, UV in metres, `edge` (metres from the
  cut's outline) and `depth` (0 at the outline, 1 at the deepest point). Its submesh 0 is flesh, 1 the edge of a
  thin shell (a lined sleeve, a plate with two sides).
- **A piece** has its triangles by mesh and submesh, its parent, bounds, volume, centre of mass, inertia for a
  density of 1 kg/m3, and its joints: each one's share of the piece, how much of that joint's surface is still
  here (`kept`, 1 = all) and where. All in the pose of the cut that made it.
- **One thread at a time** may touch a body. Hand it to a worker and copy the result out.

## The algorithm

1. **Places, not vertices.** Vertices within 0.1 mm that follow the same joints are one *weld* (texture seams,
   submesh borders, two meshes meeting). Every decision is made once per weld, so both sides of a seam agree.
2. **Posed.** Every weld is skinned with the palette and put above, below, or in the plane (within 0.1 mm:
   snapped, so no sliver appears beside it).
3. **Split.** A crossing triangle becomes two or three. A shared edge is split once: its new place is on the
   plane and on the posed edge. The new place's joints are both ends' together, the strongest 4 (or 8) kept
   and made to sum to one, and its bind place is then **solved back** through that blended matrix. So it is exactly on
   the plane now, and skins like its neighbours in the next pose. A joint twisted so far that its blend cannot be
   undone gives the place to its strongest joint alone (`CutReport::rigid`).
4. **The cut line** is what the upper side is left with and the lower side is left with, the other way round.
   A border the mesh always had, an edge inside one side, a face lying in the plane and a two-sided cloth all fall
   out of that by themselves. The edges are walked into loops; where two bodies touch in a point each keeps its own.
5. **Caps.** Outlines (counter-clockwise) and their holes are filled by a constrained Delaunay triangulation on
   whole-number coordinates, with points inside so the edge distance has somewhere to rise to. Both sides use the
   same triangles, turned round. A line that crosses itself is split where it does, and only the parts it goes
   round the right way are filled. A cap's inner points take their joints from the outline around them.
6. **Pieces**, below.
7. **Measured.** For a closed surface the integral of `x_i n_j` is volume x identity. That matrix says both whether
   a shell is closed and how large it is, with no search for its open edges. Closed: the exact integrals over
   tetrahedra, `Piece::exact`. A body in open armour: a grid of 44 cells along its longest side; a cell is inside when it
   lies between the first and last surface on the axes. That is an **estimate**, robes and skirts included (a dressed
   samurai comes out at 160 to 220 litres), so take a piece's **share** of the body's volume for its mass, not litres
   x a density.

## The rules

**Lines that do not close.** A report per line says what was done:

| Fate | When |
|---|---|
| capped | it closes |
| capped over a gap | its ends are within 15% of its length and 15 cm; over 4 cm only if it is a body's round outline and the way across meets none of it |
| hole | the inner border of a capped one |
| wrapper | an open sleeve, collar or skirt around a capped part: only the part inside is filled |
| left open | a plate, a cloth, a hair card |
| inside out | a lining alone |
| body | see below |
| under a body's face | a line, open or not, that such a face reaches: nothing to see beside it |

**`Options::core`** (off by default; on in the game). An armoured game body often has no skin where it cannot be seen: a cut through the
chest then meets a coat, a belt, a shirt and trousers, each an open sheet, and the trunk is hollow. With `core` on there is **one face for the whole body**, out to its outermost lines,
whether they close or not: on a grid of 6 mm (`cell`) in the plane, whatever a ball of 2.5 cm (`bridge`) cannot reach from outside the lines. An
opening up to twice the ball is closed over; twice that where the lines would else close nothing (a front and a back plate). The border runs on the outermost line's own
vertices. `partAt` splits the face where two parts of the body meet, `inBody` keeps it out of the space between a skirt and a leg. Until 2026-12-28 it was
a star-shaped core 4 mm clear of the nearest line; the ring round it stayed open.

**What stays together.** Triangles that share welds; what a cap joins; then loose shells by touch, measured in the
**bind** pose (arms out, so a hand resting on a hip is not part of it): 10% of a shell's surface, or 10 cm2, within
3 cm of the other. What is still loose goes to the nearest part within 20 cm that follows a joint in common.
**Two solid parts of one shell are never brought together again:** a skirt round both severed legs goes with one.

**Crumbs.** A part under 2.5 cm long or 6 cm2, or a loose rag under 150 cm2 with no thickness, goes to what it
touches, or is dropped (and counted) when it touches nothing. If one side would be only crumbs the cut is
`Grazed` and nothing changes.

**Limits.** 48 pieces and 400,000 triangles a body; over either the cut is refused and the body is as it was, as
for NaN, a short palette, or `cancelled` (asked between the stages).

## What was checked

`mesh_cut_selftest`, made-up meshes only: about 4,800 checks in 10 to 50 s, by how busy the machine is.

- 200 random planes in 200 random poses through a closed skin: no open edge; volume within 0.01% and surface within 0.1%;
  new vertices within 0.001 mm of the plane; weights sum to 1; an edge at the cut stretches no more in another
  pose than the skin's own do. Ten of the 200 cut a skin folded into itself: their line crosses itself, the volume is within
  0.5%, and the edge has a corner of the cap on it (nothing to see, but not closed by the book).
- Bamboo: 12 strokes, 12 poses, 16 pieces, then each of them again (33): no open edge.
- Planes in faces, along edges, through vertices (200 more), doubled triangles, a figure of eight, a two-sided
  cloth, a neck in a plain and in a lined collar, a skirt round two thighs, an arm folded back through the plane.
- Garbage refused; a refused or cancelled cut leaves nothing behind; the same input gives the same bits.

**The samurai's own meshes** (`--install`, five outfits, ten strokes each, then ten in a row): all 100 cut, no
triangulation failed. What they taught:

- A body is 5,400 to 6,000 loose shells, most of them hair cards. Pieces by connectivity alone would be useless.
- Two thirds of the cut lines' length closes. Limbs, boots and necks do; chests, robes and lengthwise cuts often do not.
- A stroke through the waist gives the trunk, the legs and both hands, as it should. In the crumpled lying pose hanging
  plates and skirt panels still come away by themselves in some cuts (up to 10 pieces).
- The outfits' parts leave gaps where the game hides them, so a mesh set nobody wears (skin parts alone) falls apart.
- Only the samurai was read. An enemy's meshes are the same kind (open armour over partial skin) but were **not tried**.

## Cost

The thread's own time (cycles, at the rated clock), idle priority, with the machine 100% busy with another VR game
and other builds; not measured on an idle core.

| | Triangles | Build, once a body | One cut of the whole body | A cut of a piece |
|---|---|---|---|---|
| The made-up man, dressed | 64,000 | 50 ms | 14 ms (11 to 25) | 2 ms |
| The samurai's outfits | 33,000 to 83,000 | 110 to 165 ms | 31 ms (18 to 51) | 7 to 14 ms, ten in a row |

So it is a worker's job: build at the kill or earlier, cut during the stroke, swap when it is done. A coarser
detail level costs proportionally less. The first cut allocates its scratch; later ones reuse it, but each piece's
index list is its own allocation, and so are some small lists while the parts are sorted.

## Sources

Our own code; the published ideas in it:

- S. W. Sloan, "A fast algorithm for generating constrained Delaunay triangulations", Computers & Structures 47(3),
  1993, 441-450 ([page](https://www.sciencedirect.com/science/article/abs/pii/004579499390239A)): edges put in by flipping.
- C. L. Lawson, "Software for C1 surface interpolation", 1977: points one by one, flipped until Delaunay.
- B. Mirtich, "Fast and accurate computation of polyhedral mass properties", 1996
  ([page](https://dl.acm.org/doi/abs/10.1080/10867651.1996.10487458)), and D. Eberly, "Polyhedral Mass Properties (Revisited)"
  ([PDF](https://www.geometrictools.com/Documentation/PolyhedralMassProperties.pdf)): the background for mass from triangles.
  The tetrahedron sums here are the textbook ones.
