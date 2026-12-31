import bpy
import math

OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\blender_anim_takes.txt"

def log(msg):
    print(msg)
    with open(OUT, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")

def rot_delta(act):
    # max rotation change in degrees across euler channels
    maxd = 0.0
    keys = 0
    for fc in act.fcurves:
        if not fc.data_path.startswith("rotation"):
            continue
        vals = [kp.co[1] for kp in fc.keyframe_points]
        keys += len(vals)
        if vals:
            maxd = max(maxd, abs(max(vals) - min(vals)) * 180.0 / math.pi)
    return maxd, keys

open(OUT, "w", encoding="utf-8").write("")
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=r"C:\Users\Admin\Desktop\anirtk\anirtk.fbx", automatic_bone_orientation=False)
log("ORIGINAL FBX TAKES")
for act in bpy.data.actions:
    deg, keys = rot_delta(act)
    log("take_action %s rot_delta_deg=%.3f rot_keys=%d assigned_to=%s" % (
        act.name, deg, keys,
        ",".join([o.name for o in bpy.data.objects if o.animation_data and o.animation_data.action == act]) or "-"
    ))

log("")
log("BLEND ASSIGNED ACTIONS")
bpy.ops.wm.open_mainfile(filepath=r"C:\Users\Admin\Desktop\anirtk.blend")
for obj in bpy.data.objects:
    ad = obj.animation_data
    if not ad or not ad.action:
        continue
    deg, keys = rot_delta(ad.action)
    log("obj %s action=%s rot_delta_deg=%.3f rot_keys=%d" % (obj.name, ad.action.name, deg, keys))

# Also sample evaluated rotation of each propeller at frame 1 and 5 after original import
log("")
log("ORIGINAL IMPORT EVALUATED ROTATION")
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=r"C:\Users\Admin\Desktop\anirtk\anirtk.fbx", automatic_bone_orientation=False)
scene = bpy.context.scene
for frame in (1, 3, 5):
    scene.frame_set(frame)
    for name in ("polySurface4387.001", "polySurface4387.002", "polySurface4387.003", "polySurface4387.004"):
        obj = bpy.data.objects.get(name)
        e = obj.rotation_euler
        log("frame %d %s euler_deg=(%.2f, %.2f, %.2f) action=%s" % (
            frame, name, e.x * 180 / math.pi, e.y * 180 / math.pi, e.z * 180 / math.pi,
            obj.animation_data.action.name if obj.animation_data and obj.animation_data.action else "-"
        ))
log("DONE")