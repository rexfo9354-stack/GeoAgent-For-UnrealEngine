import bpy
import os

OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\blender_anim_bind.txt"

def log(msg):
    print(msg)
    with open(OUT, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")

def dump(tag):
    log("==== %s ====" % tag)
    log("objects %d actions %d" % (len(bpy.data.objects), len(bpy.data.actions)))
    for obj in bpy.data.objects:
        ad = obj.animation_data
        action = ad.action.name if ad and ad.action else "-"
        nla = 0
        if ad:
            nla = len(ad.nla_tracks)
        log("obj %s type=%s parent=%s action=%s nla_tracks=%d" % (
            obj.name, obj.type, obj.parent.name if obj.parent else "-", action, nla
        ))
        if ad:
            for track in ad.nla_tracks:
                strips = ",".join([s.name for s in track.strips])
                log("  nla %s mute=%s strips=%s" % (track.name, track.mute, strips))
    for act in bpy.data.actions:
        users = []
        for obj in bpy.data.objects:
            ad = obj.animation_data
            if ad and ad.action == act:
                users.append(obj.name)
        fcurves = len(act.fcurves)
        paths = sorted(set([fc.data_path for fc in act.fcurves]))
        log("action %s frames=%s fcurves=%d users=%s paths=%s" % (
            act.name, tuple(act.frame_range), fcurves, ",".join(users) if users else "-", ",".join(paths)
        ))

def import_fbx(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path, automatic_bone_orientation=False)

open(OUT, "w", encoding="utf-8").write("")

files = [
    r"C:\Users\Admin\Desktop\anirtk\anirtk.fbx",
    r"C:\Users\Admin\Desktop\anirtk.fbx",
    r"D:\UrealEngie\gameBaseFatapro\Saved\anirtk_repaired.fbx",
]
for path in files:
    log("FILE %s exists=%s size=%s" % (path, os.path.isfile(path), os.path.getsize(path) if os.path.isfile(path) else -1))
    if not os.path.isfile(path):
        continue
    import_fbx(path)
    dump("import " + path)

blend = r"C:\Users\Admin\Desktop\anirtk.blend"
log("BLEND exists=%s" % os.path.isfile(blend))
if os.path.isfile(blend):
    bpy.ops.wm.open_mainfile(filepath=blend)
    dump("blend " + blend)

log("DONE")