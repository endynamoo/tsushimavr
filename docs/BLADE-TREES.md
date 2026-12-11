# The blade at trees and props

> **Status (2026-12-10):** 🧪 experimental (README): every weapon stops at Jin's body, walls, rocks and trees. Not confirmed in the headset.

2026-12-04. The owner, in the headset: "the sword collides with the environment, but some
trees and stuff are missing. I just poked a tree and it went straight through", and "can we
get collisions on the bamboo interactable, and the other material interactables?" Nothing
here was run in the game yet. Marks: **[static]** read in the code or the exe, **[log]** in
a bout log, **[guess]** inferred.

## How the drawn blade finds what it meets

`TouchSwordWorld` (CameraProbe.cpp) casts the game's own ray (`+0x5950E0`) twice for each
segment of the blade, with the mod's own filters (GroundRay.cpp):

1. `CastSolid`: entries whose flags (`[entry]+0x68`) have any of `0x2` (physical_sword.txt).
   Walls `0x3B`, rocks `0x83B` and tree trunks `0x103B` have it (RE-NOTES.md "Object flags").
   People, horses and what anybody carries are left out (real hits and guards have them).
2. `CastHard` (through `NearerHard`): entries with **none** of those flags, nor grass
   `0x200` or water `0x4`. Until now it stopped **only at a hard surface type** (Stone,
   SolidMetal, Ice, Bamboo, Wood, Tile, RiverRock) and went through everything else.

## Why some trees let it through

- **Some trees have no `0x2`.** Bout 33 met Wood with `0x1` only. Bouts 81 and 84 went through
  `Unspecified` with flags `0x1` only, 21 and 25 times in a second [log].
- **Trunks have Unspecified parts.** At a tree in bout 21 the first ray met Wood 1,899 and
  Unspecified 397 times [log]. So a tree whose collision has no `0x2` and whose surface is
  Unspecified was met by neither ray: the second one went through Unspecified, on purpose,
  because an invisible wall might be that.
- The invisible wall that was measured had **none** of the flags `0x1` to `0x400` (RE-NOTES.md),
  so stopping at `0x1` does not bring it back.
- `0x800` (rocks) and `0x1000` (trees) are only tested together by the game's box search
  `+0x5D5460` [static]; no ray filter uses them. Trees are in the same world as the rays.
- Foliage has `0x400`: leaves `0x420`, `0x428` and `0x520` (bouts 41, 62, 108, 124) [log].
- Other causes that the probe below can tell apart: a tree with no collision at all (then
  nothing is "asked about" near it), and a ray that starts inside the trunk (a ray finds
  nothing from inside a shape; the blade's line was already in the tree in bout 21).

**The fix** (`BladeLayers.h`, `blade_layers.txt`): the second ray now also stops at entries
with any of the **extra** flags `0x1 | 0x800 | 0x1000`, whatever their surface type, unless
the type is soft (Leaves, Water, Body, Grass, Fabric, Puddle, RedGoo, Ink), and it never
meets **skip** `0x400 | 0x200 | 0x4` (foliage, grass, water). The hands keep their old rule.
The first ray is unchanged.

Also seen in bout 130c [log]: the first ray meets `Leaves` with `0x2` (a hedge or a
bush with a solid shape). It stops the blade, as before. `soft` does not change the first
ray; if that should go, it is a separate change.

## Props: bamboo, lanterns, crates

- **Object types.** Every game object's vtable has a type getter at `+0x20`, `mov eax, N; ret`
  (people's 14 to 17, RE-NOTES.md). The numbers follow the class names in the exe's name
  table from `CBasic` 0: `CStep` 14, `CHero` 15, `CHorse` 16, `CStepSwap` 17 (which match),
  and `CLiveGrowthSet` 12, `CDoor` 22, `CGadget` 24, **`CBreakable` 34**,
  **`CBreakableFragment` 35**, `CDismemberFragment` 36, `CBarrier` 37, `CCart` 38 [static, in
  the 2026-11-21 copy of the exe]. The mod reads the getter's code instead of calling it
  (`groundray::TypeOf`, PropKind.h), so the offsets of the vtables do not matter.
- **How they take a hit.** In that copy, `CBreakable`'s vtable has the same damage slot
  (`+0x1D8`) as every non-person object (`+0x58A080` there; people's is their own). It reads
  the hit's flags at `+0x90` and its attacker at `+0x48` [static]. The game's sword hits other
  things than people through its physics contacts (`+0xAB5600`), which ask for the weapon's
  hit request with the thing as target (RE-NOTES.md "There are two ways to hit"). The
  strings `BREAKABLE_DAMAGE_OWNER`, `BreakableDemolished` and `HANDLE_STANDARD_BREAKABLE`
  suggest that a breakable breaks from such a hit through its script [guess].
- **What the mod does** (`prop_hits.txt`, on by default): each ray of a real swing (RealHit.cpp)
  also looks for breakables whatever their flags (`groundray::CastProp`). The first one met
  gets the katana's own hit request (`MeetProp`), once a swing, only for a cut or a thrust
  (as for enemies), with the same id as the swing. The game's side check (`MayHit`) is logged
  but not obeyed, as a prop may have no side. And the drawn blade (`TouchSwordWorld`) goes
  through breakables while the tip is at 300 cm/s or more (a swing), and stops at them when
  slower (a push or a poke).
- **Not known:** whether the hit breaks them (the headset will tell), whether bamboo stalks
  are `CBreakable` or something else (`CLiveGrowthSet`, or plain world with surface Bamboo),
  and whether bamboo-strike stands take hits at all (they are a button game,
  VR-INTERACTIONS-PLAN.md). The probe lines give the type of everything the blade meets.

## The log lines

- `bladeprobe: the second ray stops at flags 0x1801 unless the surface is soft (...), never
  at 0x604; the probe ON; blade_layers.txt ...`: at the start, and when the file changes.
- `bladeprobe: met <surface>, flags <0x..>, owner type <n> (<class>) vtable +0x.., entry ..,
  at (x, y, z), by the first ray (flags 0x2)` or `by the second ray (hard surface|flag)`:
  **once for each object** the blade meets (8 lines a second at most). One poke at a tree
  gives its flags, its surface and its class.
- `bladeprobe: the tip|the blade at <n> cm/s met nothing in <n> cm; near it: <surface>
  <flags> at <n> cm (<class>, vt ..; stops it: first ray|second ray|NO), ...; asked about <n>:
  <flags> (<class>, vt ..) ...`: when the tip moves at 150 cm/s or more and nothing stopped
  the blade in that image, at most every 0.5 s and only if something is near. "stops it: NO"
  next to a trunk is the answer: its flags and surface say what to add to `extra` or remove
  from `soft`. "asked about 0" with nothing crossed: no collision in this world.
- `swordtouch: second ray, things without flag 0x2 (it also stops at flags 0x1801 unless
  soft, never at 0x604): ...`: once a second, as before.
- `prophit: swing <n> id <n> prop <addr> (type 34 CBreakable, vt .., <surface>, part at +0x300
  as people's|NOT at +0x300) point <n> at <n> cm/s, amount <n>, cut|thrust[, side: no]`: a
  hit was sent. `prophit: prop ... not hit: <why>`: one was met and not hit (3 a second).

## blade_layers.txt (a development switch)

All optional, one per line, `#` for comments. Without the file, the defaults:

```
solid 0x2            # the first ray's flags (wins over physical_sword.txt's)
extra 0x1801         # the second ray stops at these whatever the surface; 0: as before
skip 0x604           # never met by the second ray: foliage 0x400, grass 0x200, water 0x4
soft 1 6 8 10 13 21 24 25   # surface types that `extra` does not stop at
probe on             # the bladeprobe: lines; off: none
```

Lines not understood are counted in the start line and leave their value as it was.

## The headset test (about 2 minutes)

Deploy, `sync_marks.txt` on, start the recording, then:

1. Draw the katana. **Poke three kinds of tree** slowly with the tip (a thick pine, a thin
   tree, a maple or a bamboo grove), then once quickly. Say on the video which stopped it.
2. **Poke a wooden fence**, then **a rock**, as controls (both stopped it before).
3. **Slash a bamboo stalk**, **a lantern** and **a crate or pot**, hard (a real cut), then push
   the blade slowly against another crate.
4. Sheathe. End the recording.

Then read the log:

```
grep -E "bladeprobe:|prophit:|swordtouch: second ray" tsushimavr.log
```

- Each tree should give one `bladeprobe: met` line. A tree that still lets the blade through
  gives a `met nothing ... near it:` line: its flags and class go into `extra` (or its surface
  out of `soft`) in `blade_layers.txt`, live, and the poke is tried again.
- A fence or rock line says `by the first ray (flags 0x2)`, as before.
- The cuts should give `prophit: swing ...` lines, and the props should break on the screen.
  If a lantern or crate gives a `bladeprobe: met` line with a type other than 34 or 35, that
  class is what to add to `propkind::Breakable`. A `prophit` line with no break on the screen
  means the hit reaches it but does not break it: then the next step is the game's own break
  path (a write watch on the prop while an X attack breaks one).
- The slow push should stop at the crate (no `prophit` line).

To go back: `prop_hits.txt` off in the launcher (Combat), and `extra 0` in `blade_layers.txt`.
