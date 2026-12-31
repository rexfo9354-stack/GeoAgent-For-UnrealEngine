import bpy

OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\inspect_anirtk_eval_loc.txt"
open(OUT, "w", encoding="utf-8").write("")

def log(msg):
    with open(OUT, "a", encoding="utf-8") as h:
        h.write(str(msg) + "\n")
    print(msg)

bpy.ops.wm.open_mainfile(filepath=r"C:\Users\Admin\Desktop\anirtk.blend")
scene = bpy.context.scene
for frame in (1, 3, 5):
    scene.frame_set(frame)
    dg = bpy.context.evaluated_depsgraph_get()
    for name in ("polySurface4387.001", "polySurface4387.002", "polySurface4387.003", "polySurface4387.004"):
        obj = bpy.data.objects[name]
        ev = obj.evaluated_get(dg)
        loc = ev.matrix_world.translation
        raw = obj.location
        log("f%d %s raw=(%.5f, %.5f, %.5f) eval_world=(%.5f, %.5f, %.5f) eval_loc=(%.5f, %.5f, %.5f)" % (
            frame, name, raw.x, raw.y, raw.z, loc.x, loc.y, loc.z,
            ev.location.x, ev.location.y, ev.location.z,
        ))
        ad = obj.animation_data
        if ad and ad.action:
            log("  slot=%s action=%s" % (
                getattr(getattr(ad, "action_slot", None), "identifier", None),
                ad.action.name,
            ))

act = bpy.data.actions[0]
log("fcurves mute:")
for fc in act.fcurves:
    log("  %s[%d] mute=%s hide=%s lock=%s" % (fc.data_path, fc.array_index, fc.mute, fc.hide, fc.lock))

for name in ("polySurface4387.001", "polySurface4387.002", "polySurface4387.003", "polySurface4387.004"):
    obj = bpy.data.objects[name]
    log("lock loc %s %s rot %s scale %s" % (name, tuple(obj.lock_location), tuple(obj.lock_rotation), tuple(obj.lock_scale)))

log("DONE")