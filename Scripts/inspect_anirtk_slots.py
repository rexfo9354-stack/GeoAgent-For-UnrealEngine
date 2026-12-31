import bpy

OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\inspect_anirtk_slots.txt"
open(OUT, "w", encoding="utf-8").write("")

def log(msg):
    with open(OUT, "a", encoding="utf-8") as h:
        h.write(str(msg) + "\n")
    print(msg)

bpy.ops.wm.open_mainfile(filepath=r"C:\Users\Admin\Desktop\anirtk.blend")
log("blender %s" % bpy.app.version_string)
log("actions %d" % len(bpy.data.actions))

for act in bpy.data.actions:
    log("ACTION name=%s" % act.name)
    log("  attrs action_slot? %s layers? %s slots? %s" % (hasattr(act, "slots"), hasattr(act, "layers"), hasattr(act, "slots")))
    slots = getattr(act, "slots", None)
    if slots is not None:
        log("  slots %d" % len(slots))
        for s in slots:
            log("    slot name=%s identifier=%s target=%s handle=%s" % (
                getattr(s, "name_display", getattr(s, "name", "?")),
                getattr(s, "identifier", "?"),
                getattr(s, "target_id_type", "?"),
                getattr(s, "handle", "?"),
            ))
    layers = getattr(act, "layers", None)
    if layers is not None:
        log("  layers %d" % len(layers))
        for li, layer in enumerate(layers):
            log("    layer %d name=%s strips=%d" % (li, layer.name, len(layer.strips)))
            for si, strip in enumerate(layer.strips):
                log("      strip %d type=%s" % (si, getattr(strip, "type", "?")))
                bags = getattr(strip, "channelbags", None)
                if bags is not None:
                    log("        bags %d" % len(bags))
                    for bag in bags:
                        slot = getattr(bag, "slot", None)
                        slot_name = getattr(slot, "name_display", getattr(slot, "identifier", "?")) if slot else "?"
                        fcs = list(getattr(bag, "fcurves", []))
                        log("        bag slot=%s fcurves=%d" % (slot_name, len(fcs)))
                        for fc in fcs:
                            keys = [(round(kp.co.x, 3), round(kp.co.y, 6)) for kp in fc.keyframe_points]
                            uniq = []
                            for _, y in keys:
                                if y not in uniq:
                                    uniq.append(y)
                            log("          %s[%d] uniq=%s sample=%s" % (fc.data_path, fc.array_index, uniq[:8], keys[:3]))
    log("  legacy fcurves %d" % len(act.fcurves))
    for fc in act.fcurves:
        keys = [(round(kp.co.x, 3), round(kp.co.y, 6)) for kp in fc.keyframe_points]
        log("    %s[%d] sample=%s" % (fc.data_path, fc.array_index, keys[:4]))

for obj in bpy.data.objects:
    ad = obj.animation_data
    if not ad:
        log("OBJ %s no animation_data loc=(%.4f, %.4f, %.4f)" % (obj.name, obj.location.x, obj.location.y, obj.location.z))
        continue
    slot = getattr(ad, "action_slot", None)
    slot_name = None
    slot_id = None
    if slot is not None:
        slot_name = getattr(slot, "name_display", getattr(slot, "name", "?"))
        slot_id = getattr(slot, "identifier", "?")
    log("OBJ %s loc=(%.4f, %.4f, %.4f) action=%s slot=%s slot_id=%s last_slot=%s" % (
        obj.name, obj.location.x, obj.location.y, obj.location.z,
        ad.action.name if ad.action else "-",
        slot_name, slot_id, getattr(ad, "last_slot_identifier", None),
    ))
    nla = []
    for tr in ad.nla_tracks:
        nla.append("%s muted=%s strips=%s" % (tr.name, tr.mute, [st.action.name if st.action else "-" for st in tr.strips]))
    if nla:
        log("  nla %s" % " | ".join(nla))

scene = bpy.context.scene
for frame in (1, 3, 5):
    scene.frame_set(frame)
    for name in ("polySurface4387.001", "polySurface4387.002", "polySurface4387.003", "polySurface4387.004"):
        obj = bpy.data.objects[name]
        e = obj.rotation_euler
        log("EVAL f%d %s loc=(%.4f, %.4f, %.4f) euler=(%.2f, %.2f, %.2f)" % (
            frame, name, obj.location.x, obj.location.y, obj.location.z,
            e.x*57.2958, e.y*57.2958, e.z*57.2958,
        ))
log("DONE")