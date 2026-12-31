import bpy

OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\inspect_anirtk_blend_now.txt"
open(OUT, "w", encoding="utf-8").write("")

def log(msg):
    with open(OUT, "a", encoding="utf-8") as h:
        h.write(str(msg) + "\n")
    print(msg)

bpy.ops.wm.open_mainfile(filepath=r"C:\Users\Admin\Desktop\anirtk.blend")
log("actions %d objects %d" % (len(bpy.data.actions), len(bpy.data.objects)))
for act in bpy.data.actions:
    slots = list(getattr(act, "slots", []))
    log("ACTION %s slots=%d fcurves=%d frames=%s" % (act.name, len(slots), len(act.fcurves), tuple(act.frame_range)))
    for s in slots:
        log("  slot %s id=%s" % (getattr(s, "name_display", "?"), getattr(s, "identifier", "?")))
    for fc in act.fcurves:
        keys = [(round(kp.co.x, 3), round(kp.co.y, 6)) for kp in fc.keyframe_points]
        uniq = []
        for _, y in keys:
            if y not in uniq:
                uniq.append(y)
        log("  %s[%d] mute=%s uniq=%s" % (fc.data_path, fc.array_index, fc.mute, uniq[:6]))
    layers = getattr(act, "layers", None)
    if layers is not None:
        for layer in layers:
            for strip in layer.strips:
                bags = getattr(strip, "channelbags", [])
                for bag in bags:
                    slot = getattr(bag, "slot", None)
                    slot_name = getattr(slot, "name_display", "?") if slot else "?"
                    log("  bag slot=%s fcurves=%d" % (slot_name, len(list(bag.fcurves))))
                    for fc in bag.fcurves:
                        keys = [(round(kp.co.x, 3), round(kp.co.y, 6)) for kp in fc.keyframe_points]
                        uniq = []
                        for _, y in keys:
                            if y not in uniq:
                                uniq.append(y)
                        log("    %s[%d] mute=%s uniq=%s" % (fc.data_path, fc.array_index, fc.mute, uniq[:6]))

scene = bpy.context.scene
scene.frame_set(1)
dg = bpy.context.evaluated_depsgraph_get()
for obj in bpy.data.objects:
    ad = obj.animation_data
    act = ad.action.name if ad and ad.action else "-"
    slot = "-"
    if ad and getattr(ad, "action_slot", None):
        slot = ad.action_slot.identifier
    ev = obj.evaluated_get(dg)
    loc = ev.matrix_world.translation
    log("OBJ %s parent=%s action=%s slot=%s loc=(%.4f, %.4f, %.4f) eval=(%.4f, %.4f, %.4f)" % (
        obj.name, obj.parent.name if obj.parent else "-", act, slot,
        obj.location.x, obj.location.y, obj.location.z, loc.x, loc.y, loc.z,
    ))
    if ad:
        for tr in ad.nla_tracks:
            log("  NLA %s mute=%s strips=%s" % (tr.name, tr.mute, [st.action.name if st.action else "-" for st in tr.strips]))

for frame in (1, 3, 5):
    scene.frame_set(frame)
    dg = bpy.context.evaluated_depsgraph_get()
    for name in ("polySurface4387.001", "polySurface4387.002", "polySurface4387.003", "polySurface4387.004"):
        obj = bpy.data.objects[name]
        ev = obj.evaluated_get(dg)
        e = ev.rotation_euler
        loc = ev.matrix_world.translation
        log("EVAL f%d %s loc=(%.4f, %.4f, %.4f) euler=(%.2f, %.2f, %.2f)" % (
            frame, name, loc.x, loc.y, loc.z, e.x*57.2958, e.y*57.2958, e.z*57.2958,
        ))
log("DONE")