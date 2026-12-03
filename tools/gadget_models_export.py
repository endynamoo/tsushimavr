"""Blender step of tools/gadget_models.py: the game's gourd and kunai meshes to OBJ, and their
textures to PNG.

Needs the meshes unpacked from the game's gapack_meshes.psarc (docs/ASSET-PIPELINE.md), the
Ghost of Tsushima toolkit for Blender, and for the textures the game's bitmap archives unpacked
(gapack_bitmaps*.psarc: .sps files, in folders of any depth). Run, with GM_OUT set to an output
folder:

    set GM_OUT=C:\\some\\folder
    blender.exe -b --factory-startup --python tools\\gadget_models_export.py

It writes <name>_lod0.obj (the most detailed level only) for hero_wandering_armor_bottle (the
gourd) and hero_ghost_throwing_dagger (two kunai in a strap), and in GM_OUT\\textures:
materials.json (each exported object's textures, as the game's material lists them, by
tools/gadget_models.py's OBJ object name) and a PNG of each colour or mask texture among them
(the top level, as stored: row 0 is the texture's top, where the meshes' V is 0). Then:

    python -I tools\\gadget_models.py %GM_OUT% <game>\\assets\\gadget_models.bin %GM_OUT%\\textures

GOT_TOOLS (default C:\\Apps\\_tools) holds got_toolkit and got_meshes\\meshes; GM_BITMAPS, the
folders the .sps files are under (separated by ;), defaults to got_bitmaps and got_bitmaps$a
there. A texture not found is listed in materials.json and left out; gadget_models.py then
keeps its own colour for that part.

The models and textures are the game's own, read from the player's own copy: the files are
made on that machine and not shipped (as assets/proxy_body.bin).
"""

import json
import os
import subprocess
import sys

import bpy

TOOLS = os.environ.get("GOT_TOOLS", r"C:\Apps\_tools")
MESHES = os.path.join(TOOLS, "got_meshes", "meshes")
BITMAPS = os.environ.get("GM_BITMAPS", ";".join(
    os.path.join(TOOLS, d) for d in ("got_bitmaps", "got_bitmaps$a")))
OUT = os.environ["GM_OUT"]
TEXTURES = os.path.join(OUT, "textures")
sys.path.insert(0, TOOLS)

from got_toolkit import tex_db, texture_manager  # noqa: E402
from got_toolkit.importer.core import import_selected  # noqa: E402


def sps_index(roots):
    """Lower-case .sps file name -> its path, the first found of each name."""
    index = {}
    for root in roots.split(";"):
        for folder, _, files in os.walk(root):
            for f in files:
                if f.lower().endswith(".sps"):
                    index.setdefault(f.lower(), os.path.join(folder, f))
    return index


def wanted(texture):
    """The textures gadget_models.py can use: colours (.d., and #aarrggbb constants) and the
    masks of layered materials (.ma., .mb.)."""
    t = texture.lower()
    return any(s in t for s in (".d.", ".ma.", ".mb.")) or t.startswith("#")


def decode(texconv, sps, png):
    """The .sps's top level to an RGBA PNG, as the toolkit's texture_manager does but without
    its vertical flip (and so with row 0 where V is 0)."""
    h = texture_manager.parse_sps_header(sps)
    dxgi = texture_manager.get_dxgi_format(h.fmt) if h else 0
    if not dxgi:
        return "format not known"
    compressed, block = texture_manager.get_block_info(dxgi)
    if compressed:
        size = max(1, (h.width + 3) // 4) * max(1, (h.height + 3) // 4) * block
        pitch = size
    else:
        pitch = h.width * 4
        size = pitch * h.height
    dds = png[:-4] + ".dds"
    with open(sps, "rb") as f:
        f.seek(h.data_offset)
        body = f.read(size)
    with open(dds, "wb") as f:
        texture_manager.write_dds_header(f, h.height, h.width, dxgi, pitch, compressed)
        f.write(body)
    run = subprocess.run([texconv, "-m", "1", "-f", "R8G8B8A8_UNORM", "-ft", "png", "-y",
                          "-o", os.path.dirname(png), dds], capture_output=True, text=True)
    os.remove(dds)
    if not os.path.exists(png):
        return "texconv: " + (run.stdout + run.stderr).strip()[-200:]
    return ""


materials = {}
for name in ("hero_wandering_armor_bottle", "hero_ghost_throwing_dagger"):
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    xmesh = os.path.join(MESHES, name + ".xmesh")
    import_selected(bpy.context, xmesh, None, True, "")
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
    # The material of each object (as the toolkit's importer finds it).
    xpps = os.path.join(MESHES, name + ".xpps")
    if not os.path.exists(xpps):
        xpps = os.path.join(MESHES, "hero.xpps")
    db = os.path.join(MESHES, "game.sprig.texmeshman")
    for obj in keep:
        found = tex_db.find_materials(xpps, int(obj.name.split("_")[1], 16), db)
        materials[obj.name] = [t for t in found if t.lower().endswith(".sps")]
        print("GM:  ", obj.name, "textures", found)

os.makedirs(TEXTURES, exist_ok=True)
texconv = texture_manager.get_texconv_binary(None)
index = sps_index(BITMAPS)
print("GM: %d .sps files under %s; texconv %s" % (len(index), BITMAPS, texconv))
decoded, missing = [], []
# The bombs' own textures too: they have no mesh in the game (gadget_models.py BOMBS).
BOMB_TEXTURES = ("fxt_gn_018_stickybomb.msac.d.0.sps", "fxt_gn_026_smokebomb.msac.d.0.sps")
for texture in sorted({t for ts in materials.values() for t in ts if wanted(t)} |
                      set(BOMB_TEXTURES)):
    sps = index.get(texture.lower())
    png = os.path.join(TEXTURES, texture[:-4] + ".png")
    why = "not found" if not sps else ("no texconv" if not texconv else decode(texconv, sps, png))
    (missing if why else decoded).append(texture)
    print("GM:  ", texture, "->", ("missing: " + why) if why else png)
with open(os.path.join(TEXTURES, "materials.json"), "w") as f:
    json.dump({"objects": materials, "decoded": decoded, "missing": missing}, f, indent=1)
print("GM: %d textures decoded, %d missing, in %s" % (len(decoded), len(missing), TEXTURES))
