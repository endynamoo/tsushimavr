"""Blender step of tools/gadget_models.py: the game's gourd and kunai meshes to OBJ.

Needs the meshes unpacked from the game's gapack_meshes.psarc (docs/ASSET-PIPELINE.md) and the
Ghost of Tsushima toolkit for Blender. Run, with GM_OUT set to an output folder:

    set GM_OUT=C:\\some\\folder
    blender.exe -b --python tools\\gadget_models_export.py

It writes <name>_lod0.obj (the most detailed level only) for hero_wandering_armor_bottle (the
gourd) and hero_ghost_throwing_dagger (two kunai in a strap). Then:

    python -I tools\\gadget_models.py %GM_OUT% <game folder>\\assets\\gadget_models.bin

The models are the game's own, read from the player's own copy: the file is made on that
machine and not shipped (as assets/proxy_body.bin).
"""

import os
import sys

import bpy

TOOLS = os.environ.get("GOT_TOOLS", r"C:\Apps\_tools")
MESHES = os.path.join(TOOLS, "got_meshes", "meshes")
OUT = os.environ["GM_OUT"]
sys.path.insert(0, TOOLS)

from got_toolkit.importer.core import import_selected  # noqa: E402

for name in ("hero_wandering_armor_bottle", "hero_ghost_throwing_dagger"):
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    import_selected(bpy.context, os.path.join(MESHES, name + ".xmesh"), None, True, "")
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    best = min(int(o.name.split("_")[0][3:]) for o in meshes)  # LOD1536 is the most detailed
    keep = [o for o in meshes if o.name.startswith("LOD%d_" % best)]
    bpy.ops.object.select_all(action="DESELECT")
    for obj in keep:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = keep[0]
    path = os.path.join(OUT, name + "_lod0.obj")
    bpy.ops.wm.obj_export(filepath=path, export_selected_objects=True, export_materials=False,
                          export_normals=True, export_uv=True)
    print("GM:", name, "LOD", best, [o.name for o in keep], "->", path)
