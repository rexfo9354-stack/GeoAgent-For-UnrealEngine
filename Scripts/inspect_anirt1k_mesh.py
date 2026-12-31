import bpy
OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\inspect_anirt1k_mesh.txt"
open(OUT, "w", encoding="utf-8").write("")
def log(msg):
    with open(OUT, "a", encoding="utf-8") as h:
        h.write(str(msg) + "\n")
    print(msg)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=r"C:\Users\Admin\Desktop\anirt1k.fbx", automatic_bone_orientation=False)
for obj in [o for o in bpy.data.objects if o.type=="MESH"]:
    mesh = obj.data
    tris = quads = ngons = 0
    for p in mesh.polygons:
        if p.loop_total == 3:
            tris += 1
        elif p.loop_total == 4:
            quads += 1
        else:
            ngons += 1
    tangents = "ok"
    try:
        mesh.calc_tangents()
    except Exception as exc:
        tangents = "fail %s" % exc
    log("mesh %s verts %d polys %d tris %d quads %d ngons %d uv %d tangents %s" % (
        obj.name, len(mesh.vertices), len(mesh.polygons), tris, quads, ngons, len(mesh.uv_layers), tangents
    ))
log("DONE")