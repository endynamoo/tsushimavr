# Asset / model pipeline

> **Old notes from 2026-11-21.** They describe an earlier drawn body. The mod now poses
> the game's own Jin instead. Nothing extracted from the game may be added to this
> repository. `assets/jin_body.obj` broke that rule and was removed on 2026-11-30. The
> paths below are on the original development computer.

## Tooling

- `C:\Apps\_tools\UnPSARC` — MIT PSARC unpacker/packer, built with MSBuild
  (`UnPSARC.exe` in `bin\x64\Release`). The project targeted .NET 4.8; retargeted
  to the installed 4.7.2 reference assemblies and restored NuGet packages.
- `C:\Apps\_tools\got_toolkit` — MIT Blender toolkit (`coolab342/Ghost-of-Tsushima-Toolkit-for-Blender`).
- `C:\Apps\_tools\blender-4.5.3.zip` — Blender 4.5.3 portable download.

## Extracted meshes

```
UnPSARC.exe gapack_meshes.psarc C:\Apps\_tools\got_meshes
Unpacking done! | 2371 of 2371 Files Exported
```

2370 `.xmesh` files, including the Jin body parts:

- `hero_body_torso.xmesh`
- `hero_body_chest.xmesh`
- `hero_body_legs.xmesh`
- `hero_body_lowerbody.xmesh`
- `hero_body_hands.xmesh`, finger/forearm/upper-arm parts
- `hero_body_feet.xmesh`, shoulders
- `hero_head.xmesh`
- `hero_samurai_armor_*.xmesh`, armor masks and ropes
- katana/bow meshes (`bow_*`, `*katana*`) and masks

## Metadata

`gapack_misc_g.psarc` extracted to `C:\Apps\_tools\got_misc`:

- `game.sprig.texmeshman` (108 MB texture mesh database)
- 2202 `.xpps` files

**`hero.xpps` was located in `gapack_misc_h.psarc`** (23.8 MB) and copied next to
the hero meshes with `game.sprig.texmeshman`:

```
C:\Apps\_tools\got_meshes\meshes\hero.xpps
C:\Apps\_tools\got_meshes\meshes\game.sprig.texmeshman
```


## Blender import — verified

Add-on enabled in Blender's user addons path; headless import now registers
`scene.ghost_tool` (no more material errors):

```
HERO_TEX: addon enabled True
HERO_TEX: hero_body_torso.xmesh => SUCCESS: Imported 5
...
HERO_TEX: hero_head.xmesh => SUCCESS: Imported 30
HERO_TEX: saved C:\Apps\_tools\hero_textured.blend
HERO_TEX: exported C:\Apps\_tools\hero_runtime.glb
```

Runtime exports:

```
hero_runtime.glb                    4.3 MB
hero_runtime_firstperson.glb        4.3 MB (head collection hidden)
hero_firstperson_oriented.glb       4.3 MB (axis reorientation applied)
```

Blend files: `hero_textured.blend`, `hero_textured_firstperson.blend`,
`hero_firstperson_oriented.blend` (~20.4 MB each).
Materials present: 1, images: 1 (requires extracted `.sps` texture root for full
textures).


Output files are 20.4 MB each. The first-person variant hides the entire
`hero_head` collection, including `GhostArmature.005` and its 30 head meshes.

Script: `C:\Apps\_tools\build_hero.py`.
Preview render: `C:\Apps\_tools\hero_preview.png` (workbench, 768×768).

Per-part bounds (world units; the source mesh is T-pose, Y-down, Z-lateral):

```
hero_body_torso    1594 verts  x[-13.8,16.8]  y[-151.0,-93.3]  z[-20.1,20.3]
hero_body_lowerbody 2157 verts x[-11.2,16.5]  y[-104.3,-43.8]  z[-19.8,19.7]
hero_body_legs      841 verts  x[-7.5,8.0]     y[-47.2,-18.5]   z[-23.7,23.3]
hero_body_hands    3078 verts  x[-7.2,4.7]     y[-150.9,-142.4] z[-83.3,83.2]  (T-pose arms)
hero_head          32528 verts x[-39.6,16.1]   y[-181.0,0.0]    z[-13.9,13.9]
```

The head file contains headgear/hair submeshes as well as the head, which is why it
is 32k verts and extends to y=0.


## In-game static body renderer — verified

(Removed 2026-12-03: the debug overlay's static `jin_body.obj` body and its `MeshRenderer` are gone; nothing reads that file.) `src/game/MeshRenderer.cpp` loads `jin_body.obj` beside the game exe and draws it
in the XR image with its own root signature/PSO and flat-shaded triangles.

Current evidence:

```
mesh: Jin body loaded (13331 triangles)
mesh: first draw world=(0.05,-0.02,-0.97)
```
After adding the arm meshes the OBJ contains:

```
OBJ: meshes 66
OBJ: exported 14902 verts 24108 faces
```

The right-eye monitor shows Jin's actual headless body with **both arms**, torso,
legs and hands. It is currently drawn in NDC debug space (T-pose), so it follows
the view rather than the world; the next step is to apply the armature/world
transform and VRIK pose.



## A-pose runtime body

The arm parts were rotated -72 deg (left) / +72 deg (right) around shoulder pivots and the hands were rotated per side, then exported:

```nAPOSE: moved arm objects 30
APOSE: exported jin_body_apose.obj
```n
The in-game renderer now shows Jin's real headless body with arms down and hands attached. The exported OBJ goes beside the game exe, and is not part of this repository. Blender scripts are in `tools/blender/`.

