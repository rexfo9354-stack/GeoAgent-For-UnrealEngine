import bpy

OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\inspect_anirtk_blend_pos.txt"
open(OUT, "w", encoding="utf-8").write("")

def log(msg):
    with open(OUT, "a", encoding="utf-8") as h:
        h.write(str(msg) + "\n")
    print(msg)

bpy.ops.wm.open_mainfile(filepath=r"C:\Users\Admin\Desktop\anirtk.blend")
log("objects %d actions %d" % (len(bpy.data.objects), len(bpy.data.actions)))

for obj in bpy.data.objects:
    act = obj.animation_data.action.name if obj.animation_data and obj.animation_data.action else "-"
    parent = obj.parent.name if obj.parent else "-"
    log("obj %s parent=%s loc=(%.4f, %.4f, %.4f) world=(%.4f, %.4f, %.4f) rot_mode=%s action=%s" % (
        obj.name, parent, obj.location.x, obj.location.y, obj.location.z,
        obj.matrix_world.translation.x, obj.matrix_world.translation.y, obj.matrix_world.translation.z,
        obj.rotation_mode, act,
    ))

for act in bpy.data.actions:
    log("ACTION %s frames=%s fcurves=%d" % (act.name, tuple(act.frame_range), len(act.fcurves)))
    for fc in act.fcurves:
        keys = [(round(kp.co.x, 3), round(kp.co.y, 6)) for kp in fc.keyframe_points]
        uniq = []
        for _, y in keys:
            if y not in uniq:
                uniq.append(y)
        log("  %s[%d] keys=%d uniq=%s sample=%s" % (fc.data_path, fc.array_index, len(keys), uniq[:6], keys[:4]))

scene = bpy.context.scene
for frame in (1, 3, 5):
    scene.frame_set(frame)
    for name in ("polySurface4387.001", "polySurface4387.002", "polySurface4387.003", "polySurface4387.004"):
        obj = bpy.data.objects.get(name)
        log("frame %d %s loc=(%.4f, %.4f, %.4f) world=(%.4f, %.4f, %.4f)" % (
            frame, name, obj.location.x, obj.location.y, obj.location.z,
            obj.matrix_world.translation.x, obj.matrix_world.translation.y, obj.matrix_world.translation.z,
        ))

log("DONE")