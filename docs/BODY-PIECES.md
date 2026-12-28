# A body cut into pieces: the physics (2026-12-22)

The owner: "It's time to start working complete mesh slicing, for now it should be something that triggers on
kill and stays live until rag doll and mesh is freed, allowing to bambo slice enemies into other little meshes."

`src/game/BodyPieces.h`, pure, on [RAGDOLL.md](RAGDOLL.md)'s solver and numbers. **Nothing calls it in the game
yet; nothing here has been seen in the headset.** Selftest: `body_pieces_selftest` (524 checks, about 10 s).

![Six bodies cut, the solver's own output](mesh-slicing/pieces.png)

*One colour a piece, red the cut faces. The shapes are the physics' solids, not the mesh. Made by
`body_pieces_selftest dump` and `tools/pieces_image.py`.*

## The model

- **Whole, he is the ragdoll's.** `Sliced::Begin` takes its 12 bodies (`Ragdoll.h` has 12, not 14); `Follow` keeps
  up with it. From the first cut on `sliced()` is true and the ragdoll must no longer be stepped or written.
- **Each body is a closed convex solid** (its capsule as 14 or 18 points). A plane divides a convex solid into at most
  two, so mass, centre and inertia of the parts are exact, however many cuts. The parts touch at the cut and nowhere
  overlap, so nothing has to be pushed apart.
- **A joint holds on each side where both solids still have flesh at it.** So a cut across a thigh severs it, and a cut
  from head to groin leaves two halves that each keep their spine, neck and knees. Each connected set is a piece.
- **Poses are per piece, always all 17 roles.** Both halves of a cut thigh have a thigh. A joint the piece has no flesh
  of (`own` false) moves rigidly with its nearest part, so skin weighted across the cut does not stretch.
- **A piece under `lump` (3 kg), or of one solid, is one rigid body.** A bigger one keeps limp joints with the ragdoll's
  limits and damping.
- **A shaving** (under 10 % of the uncut body) stays with the rest; no piece under 0.2 kg is made.

## A stroke into a cut: `StrokeReader`

The blade's swept surface inside a piece is summed over the whole pass. Its area as a vector is the plane's normal and its
middle the plane's point, so one shaky image does not turn the cut, and going in and back out cancels.

A cut needs:

| Word | Default | What |
|---|---|---|
| `cover` | 0.6 | of the cross-section swept by the blade. This refuses pokes, scrapes and strokes that stop inside |
| `speed` | 2.5 m/s | mean, along the part of the blade in him, in **real** seconds, his own motion not counted |
| `straight` | 0.7 | of the surface in one plane |
| `flat` | 50 deg | edge against motion; only when the edge is given (nothing in the mod knows it today) |

No heavy swing, no two hands, no Mushin: easier than `corpse_cut` (3.5 m/s) and than any gate in
[MESH-SLICING.md](MESH-SLICING.md) section 3.

- Only solids that were swept are cut. The tip through an arm takes the arm; the trunk beside it stays whole even where
  the plane meets it.
- The cut happens when the blade is out, or at 90 % swept. The same stroke leaves what it has cut alone for 0.35 s.
- Two blades: each has its own pass, and an unfinished pass goes on in the pieces the other blade has just made.
- The killing stroke: `ReadKill` replays the last 0.2 s.
- Everything else comes back as a `Verdict` with a reason, place and speed: give those to the existing corpse hit.

## The motion at the cut

Every joint stays where it is. Then:

| Word | Default | What |
|---|---|---|
| `push`, `push_most` | 1.2 kg, 2.2 m/s | the blade's weight behind each piece, along its way |
| `swing`, `swing_most` | 0.3, 7 m/s | the blade's way with this share of its speed, by how light the piece is beside what it was cut from (or by itself): a hand all of it, half a man a quarter |
| `lift` | 2.5 m/s | up, at 15 m/s of the blade; twice that from below, none straight down (half of a downward throw goes out along the ground instead) |
| `swing_far` | 3.5 m | the farthest that carries a piece before it lands; and never at the player's face (`SetEye`) |
| `slip` | 0.9 m/s | the two sides slide past each other along the plane; the lighter one goes with the blade |
| `apart` | 0.35 m/s | along the normal |
| `spin_most` | 6 rad/s | from the push at the cut face |
| `wet`, `wet_for` | 0.12, 1.2 s | friction of a fresh cut face |
| `lying`, `part` | 0.2, 0.7 m/s | a lying piece gets a fifth of it, and moves aside just enough to show the cut |
| `topple`, `stand` | 0.35 m/s, 0.45 s | a piece on its feet is only tipped over them, while its joints give way |

All the numbers, with bounds, are `Tuning` and `kTuningRows` (names ready for a switch file or live words).

## Rest and contact

- Ground: any `ragdoll::Ground`. **What was already deep in it is lifted out without gaining speed.** The ragdoll's rule
  (the last 2 cm out in one substep) threw limp pieces at 6-9 m/s here when the ground was raised 30 cm under them.
  `Ragdoll.h` still has it.
- Piece against piece of the same man: face against points, at most four. Crossing limbs meet up to 1 cm early. Not one
  man's pieces against another's: use `Capsule` and `Push`, as `Touch` does now.
- **Sleep is by place, not speed**: 4 mm in 0.3 s. So trembling ends in sleep. From 1.5 s a touching piece is slowed, from
  5 s a slow one sleeps. It wakes for a push of 0.15 m/s, for a cut beside it, for ground that changed by 2 cm, or
  when what it lies on moves.
- A piece whose state goes bad stays where it last was, asleep. It never disappears.

## Measured [test]

| | |
|---|---|
| Any joint at the cut, and at the hand-over from the ragdoll | under 0.1 mm |
| A cut in the air | exactly the blade's push for each piece, nothing across its way |
| 128 clean strokes, 45-120 images a second, 3-16 m/s | all cut, each part once |
| One image late, the man flying at 3 m/s | the plane 2.8 cm off |
| 12 strokes standing, falling, lying | 26-32 pieces; asleep 1.3-4.9 s after the last |
| 300 random strokes on 30 men | 288 cut something; all asleep within 4.6 s; no bad state |
| Stairs | asleep at 5.0 s; pieces roll down up to 10 m and reach the 9 m/s cap |
| Under the ground | 3.2 cm for a moment, 1 mm at rest |
| Mushin: a tenth of the time an image | trunks 1.7 cm from the normal fall after 0.5 s |
| 5 men in 8 pieces, 93 moving solids | about 500 us an image; asleep 1.5 us |
| One cut / one blade read against all five | about 60 us / 4 us |

Times are the middle of a busy machine at idle priority. For scale, one whole ragdoll took 56-122 us a step in bout 405.

## Limits

- 32 pieces a man (`most`), 72 in all (`mostAll`). Past them **the cut is refused, not the frame** (`Why::Full`).
- `LetGo` first names the oldest cut body that is asleep and was not cut in the last 3 s; let it go whole.
- `RateFor` gives fewer substeps past 48 moving solids. A `Sliced` is 327 KB: make them once, not at a kill.
- No walls, as the ragdoll. No gyroscopic turn. Feet and hands are part of the shin and forearm. Brutes work if their rig
  maps (thicker solids would fit better); animals need their own bodies table.

## What the game side must do

**At the kill:** once the slot's `Ragdoll` is ready: `Begin(ragdoll, tuning)`, then `ReadKill` for each blade instead of
`Read` in that image. When the killing blow is likely a clean cut, give the ragdoll about a third of the usual throw [guess]:
otherwise both halves fly off together.

**Every image** (camera update, under the slot's lock, where `Touch` runs), in the solver's shifted metres:

1. `Follow(ragdoll)` while he is whole.
2. `Feed` each blade (guard, tip, real seconds; `ok` false when it is not held), then `Read` each body.
3. Before that, `LetGo`; if it says refuse, skip `Read`.
4. For each cut: `result.pieceOf[side][role]` says which piece skin on that side goes with, `cutRoles` which roles' skin is
   divided at all. **Assign triangles by their main joint's role with this, not by mesh connectivity**: a skirt that joins two
   legs is otherwise stretched between them. `record(i)` keeps the plane and the pose it was given in, for another LOD.
5. Optional: `SetSolid(piece, volume, centre, inertia)` from `MeshCut.h`. A mesh with holes is refused.

**Every pose job:** `Step(worldDt, RateFor(moving))` with `RagdollDrive.h Clock`, then `GetPose(id)` for each piece.

**The ground:** `GroundNeed` gives the middle and reach. A 3x3 grid at 1.2 m is too coarse for pieces: cast 5x5 at
0.5 m, a few rays an image, and again when a piece has moved.

**The end:** `End()` with the ragdoll's `Release`, whatever the reason: despawn, load, menu, unloading. Three of today's
paths have to change for a cut body, because the game's pose would show him whole again:

- the hand-back to the game's pose (`HandBack`, `BeginLeaving`): only let him go when he can no longer be seen;
- "asleep and over 20 m from Jin";
- the arm and neck cuts on corpses (`CutsCorpse`): slicing takes their place.

**Nothing holds the corpse.** No code in the mod keeps the game from freeing a dead man; `RagdollGame.cpp` only notices
(`his palette is gone or moved`). In bouts 405 and 407 that came 9 to 207 s after death, about 50 s in the middle; in bout
409 at 0 to 23 s. The pieces must end there, or a hold has to be found.
