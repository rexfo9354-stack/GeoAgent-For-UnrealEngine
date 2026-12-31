import bpy
import math
OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\inspect_anirt1k_export.txt"
open(OUT, "w", encoding="utf-8").write("")
def log(msg):
    with open(OUT, "a", encoding="utf-8") as h:
        h.write(str(msg) + "\n")
    print(msg)
path = r"C:\Users\Admin\Desktop\anirt1k.fbx"
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=path, automatic_bone_orientation=False)
log("objects %d meshes %d armatures %d actions %d" % (
    len(bpy.data.objects),
    len([o for o in bpy.data.objects if o.type=="MESH"]),
    len([o for o in bpy.data.objects if o.type=="ARMATURE"]),
    len(bpy.data.actions),
))
for obj in bpy.data.objects:
    act = obj.animation_data.action.name if obj.animation_data and obj.animation_data.action else "-"
    log("obj %s type=%s parent=%s action=%s" % (obj.name, obj.type, obj.parent.name if obj.parent else "-", act))
for act in bpy.data.actions:
    log("action %s frames=%s fcurves=%d" % (act.name, tuple(act.frame_range), len(act.fcurves)))
scene = bpy.context.scene
for frame in (1, 3, 5):
    scene.frame_set(frame)
    for name in ("polySurface4387.001", "polySurface4387.002", "polySurface4387.003", "polySurface4387.004"):
        obj = bpy.data.objects.get(name)
        if not obj:
            log("missing " + name)
            continue
        e = obj.rotation_euler
        log("frame %d %s euler_deg=(%.2f, %.2f, %.2f)" % (frame, name, e.x*180/math.pi, e.y*180/math.pi, e.z*180/math.pi))
log("DONE")