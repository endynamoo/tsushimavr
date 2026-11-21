import bpy
import os
import sys
import traceback

MESH_DIR = r"C:\Apps\_tools\got_meshes\meshes"
PARTS = [
    "hero_body_torso.xmesh",
    "hero_body_chest.xmesh",
    "hero_body_legs.xmesh",
    "hero_body_lowerbody.xmesh",
    "hero_body_hands.xmesh",
    "hero_body_shoulders.xmesh",
    "hero_body_l_upper_arm.xmesh",
    "hero_body_l_lower_arm.xmesh",
    "hero_body_l_fore_arm.xmesh",
    "hero_body_r_upper_arm.xmesh",
    "hero_body_r_lower_arm.xmesh",
    "hero_body_r_fore_arm.xmesh",
    "hero_body_feet.xmesh",
    "hero_head.xmesh",
]
FULL_BLEND = r"C:\Apps\_tools\hero_textured.blend"
GLB_PATH = r"C:\Apps\_tools\hero_runtime.glb"

try:
    bpy.ops.preferences.addon_enable(module="got_toolkit")
    print("HERO_TEX: addon enabled", hasattr(bpy.context.scene, "ghost_tool"))
    from got_toolkit.importer.core import import_selected

    for part in PARTS:
        path = os.path.join(MESH_DIR, part)
        result = import_selected(bpy.context, path, None, True,
                                 os.path.join(MESH_DIR, "game.sprig.texmeshman"))
        print("HERO_TEX:", part, "=>", result)

    bpy.ops.wm.save_as_mainfile(filepath=FULL_BLEND)
    print("HERO_TEX: saved", FULL_BLEND)
    bpy.ops.export_scene.gltf(filepath=GLB_PATH, export_format="GLB",
                              use_selection=False, export_yup=True)
    print("HERO_TEX: exported", GLB_PATH)
except Exception as exc:
    print("HERO_TEX: FAILED", repr(exc))
    traceback.print_exc()

