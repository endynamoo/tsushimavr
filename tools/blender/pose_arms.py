import bpy
from mathutils import Vector, Matrix
from math import radians

bpy.ops.wm.open_mainfile(filepath=r"C:\Apps\_tools\hero_textured_firstperson.blend")

pivot_left = Vector((0.0, -145.0, 25.0))
pivot_right = Vector((0.0, -145.0, -26.0))
rot_left = Matrix.Rotation(radians(-72), 4, "X")
rot_right = Matrix.Rotation(radians(72), 4, "X")

moved = 0
for col in bpy.data.collections:
    name = col.name.lower()
    if "_l_upper_arm" in name or "_l_lower_arm" in name or "_l_fore_arm" in name:
        rot, pivot = rot_left, pivot_left
    elif "_r_upper_arm" in name or "_r_lower_arm" in name or "_r_fore_arm" in name:
        rot, pivot = rot_right, pivot_right
    elif name == "hero_body_hands":
        for obj in col.objects:
            if obj.type != "MESH":
                continue
            mw = obj.matrix_world.copy()
            inv = mw.inverted()
            for v in obj.data.vertices:
                world = mw @ v.co
                if world.z >= 0.0:
                    world = pivot_left + rot_left @ (world - pivot_left)
                else:
                    world = pivot_right + rot_right @ (world - pivot_right)
                v.co = inv @ world
            obj.data.update()
        continue
    else:
        continue
    for obj in col.objects:
        if obj.type != "MESH":
            continue
        mw = obj.matrix_world.copy()
        inv = mw.inverted()
        for v in obj.data.vertices:
            world = mw @ v.co
            world = pivot + rot @ (world - pivot)
            v.co = inv @ world
        obj.data.update()
        moved += 1

print("APOSE: moved arm objects", moved)
for col in list(bpy.data.collections):
    if "head" in col.name.lower():
        for obj in list(col.objects):
            bpy.data.objects.remove(obj, do_unlink=True)
bpy.ops.wm.save_as_mainfile(filepath=r"C:\Apps\_tools\hero_textured_apose.blend")
bpy.ops.wm.obj_export(filepath=r"C:\Apps\_tools\jin_body_apose.obj",
                      export_selected_objects=False,
                      export_materials=False,
                      export_normals=True,
                      export_uv=False)
print("APOSE: exported jin_body_apose.obj")


