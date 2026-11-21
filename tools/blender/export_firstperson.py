import bpy

bpy.ops.wm.open_mainfile(filepath=r"C:\Apps\_tools\hero_textured.blend")
hidden = []
for col in bpy.data.collections:
    if "head" in col.name.lower():
        for obj in col.objects:
            obj.hide_viewport = True
            obj.hide_render = True
            hidden.append(obj.name)
print("HERO_GLB: hidden", len(hidden), hidden[:3])
bpy.ops.wm.save_as_mainfile(filepath=r"C:\Apps\_tools\hero_textured_firstperson.blend")
bpy.ops.export_scene.gltf(filepath=r"C:\Apps\_tools\hero_runtime_firstperson.glb",
                          export_format="GLB", use_selection=False, export_yup=True)
print("HERO_GLB: exported firstperson")
print("HERO_GLB: materials", len(bpy.data.materials), "images", len(bpy.data.images))
