# Asset / model pipeline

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

The Blender toolkit expects `hero.xpps` next to the `.xmesh`. That file was not in
`misc_g` or `misc_i`; `gapack_misc_c` extraction is in progress. Once located, copy
`hero.xpps` and `game.sprig.texmeshman` next to the chosen `hero_body_*.xmesh`.

## Next

1. Unzip Blender and enable `got_toolkit` as an add-on.
2. Copy `hero.xpps` + `game.sprig.texmeshman` beside the hero mesh.
3. Import `hero_body_torso.xmesh` (and head/legs/arms) headless, save a `.blend`.
4. Remove/hide the head submesh for first-person; keep a separate full-head model
   for cutscenes.
5. Export/inject the edited mesh, or use the imported mesh for the VR body proxy.
