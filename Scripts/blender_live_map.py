import bpy
OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\blender_live_map.txt"
open(OUT, "w", encoding="utf-8").write("")
def log(msg):
    with open(OUT, "a", encoding="utf-8") as h:
        h.write(str(msg) + "\n")
    print(msg)
bpy.ops.wm.open_mainfile(filepath=r"C:\Users\Admin\Desktop\anirtk.blend")
log("blend actions %d" % len(bpy.data.actions))
for name in ("polySurface4387.001", "polySurface4387.002", "polySurface4387.003", "polySurface4387.004"):
    obj = bpy.data.objects.get(name)
    act = obj.animation_data.action.name if obj and obj.animation_data and obj.animation_data.action else "-"
    log("%s -> %s" % (name, act))
for act in bpy.data.actions:
    log("action %s" % act.name)
log("DONE")