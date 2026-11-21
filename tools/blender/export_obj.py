import bpy
import mathutils

bpy.ops.wm.open_mainfile(filepath=r"C:\Apps\_tools\hero_textured_firstperson.blend")

# Keep only visible body meshes (head collection already hidden).
for obj in list(bpy.data.objects):
    if obj.type == "MESH" and obj.hide_render:
        bpy.data.objects.remove(obj, do_unlink=True)

meshes = [o for o in bpy.data.objects if o.type == "MESH"]
print("OBJ: meshes", len(meshes))
for obj in bpy.data.objects:
    if obj.type == "ARMATURE":
        obj.hide_viewport = True

# Join body meshes.
bpy.ops.object.select_all(action="DESELECT")
for obj in meshes:
    obj.select_set(True)
bpy.context.view_layer.objects.active = meshes[0]
bpy.ops.object.join()
joined = bpy.context.view_layer.objects.active
joined.name = "JinBody"

# Apply object transform so world coordinates are baked.
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

# Export OBJ.
bpy.ops.wm.obj_export(filepath=r"C:\Apps\_tools\jin_body.obj",
                      export_selected_objects=True,
                      export_materials=False,
                      export_normals=True,
                      export_uv=False)
print("OBJ: exported", len(joined.data.vertices), "verts", len(joined.data.polygons), "faces")
print("OBJ: dimensions", tuple(round(v, 2) for v in joined.dimensions))
