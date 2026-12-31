# -*- coding: utf-8 -*-
"""Read-only probe: why new_scene2 buildings are missing after restart."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_scene2_missing_status.txt"
HANDLE = unreal.Vector(90020.0, -88790.0, -24700.0)
FAR = unreal.Vector(51799543.0, -352481669.0, -24700.0)
NEAR_R = 1500000.0
FAR_R = 1500000.0


def log(msg):
    unreal.log("PROBE_MISS " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def dist(a, b):
    dx = a.x - b.x
    dy = a.y - b.y
    dz = a.z - b.z
    return (dx * dx + dy * dy + dz * dz) ** 0.5


def desc_label(desc):
    try:
        return str(desc.label)
    except Exception:
        try:
            return str(desc.get_editor_property("label"))
        except Exception:
            return ""


def desc_class(desc):
    native = getattr(desc, "native_class", None)
    if native is None:
        return ""
    try:
        return native.get_name()
    except Exception:
        return str(native)


def desc_center(desc):
    try:
        bounds = desc.bounds
        return (bounds.min + bounds.max) * 0.5
    except Exception:
        return None


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f rot p=%.1f y=%.1f r=%.1f" % (cam.x, cam.y, cam.z, rot.pitch, rot.yaw, rot.roll))
log("camera_to_handle %.1f" % dist(cam, HANDLE))
log("camera_to_far %.1f" % dist(cam, FAR))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
log("loaded %d" % len(actors))

scene = None
shape_loaded = 0
shape_near = 0
shape_far = 0
shape_other = 0
hidden = 0
samples = 0
sx = sy = sz = 0.0
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
    except Exception:
        label = ""
    cls = ""
    try:
        cls = actor.get_class().get_name()
    except Exception:
        pass
    if cls == "DatasmithSceneActor" and label == "new_scene2":
        scene = actor
    if not label.startswith("Shape"):
        continue
    shape_loaded += 1
    try:
        if actor.is_hidden_ed() or actor.is_hidden():
            hidden += 1
    except Exception:
        pass
    loc = actor.get_actor_location()
    sx += loc.x
    sy += loc.y
    sz += loc.z
    if dist(loc, HANDLE) <= NEAR_R:
        shape_near += 1
    elif dist(loc, FAR) <= FAR_R:
        shape_far += 1
    else:
        shape_other += 1
    if samples < 6:
        log("loaded_shape %s %.1f,%.1f,%.1f" % (label, loc.x, loc.y, loc.z))
        samples += 1

if shape_loaded:
    log("loaded_shape_center %.1f,%.1f,%.1f" % (sx / shape_loaded, sy / shape_loaded, sz / shape_loaded))
log("loaded_shape %d near %d far %d other %d hidden %d" % (shape_loaded, shape_near, shape_far, shape_other, hidden))

if scene is None:
    log("scene_loaded False")
else:
    loc = scene.get_actor_location()
    log("scene_loaded True handle %.1f,%.1f,%.1f" % (loc.x, loc.y, loc.z))
    rel_n = 0
    rel_loaded = 0
    rel_near = 0
    rel_far = 0
    try:
        value = scene.get_editor_property("related_actors")
        items = [a for a in value.values() if a and a != scene]
        rel_n = len(items)
        for actor in items:
            try:
                aloc = actor.get_actor_location()
            except Exception:
                continue
            rel_loaded += 1
            if dist(aloc, HANDLE) <= NEAR_R:
                rel_near += 1
            elif dist(aloc, FAR) <= FAR_R:
                rel_far += 1
        if items:
            sample = items[0]
            sl = sample.get_actor_location()
            log("related_sample %s %.1f,%.1f,%.1f" % (sample.get_actor_label(), sl.x, sl.y, sl.z))
    except Exception as exc:
        log("related_err %s" % exc)
    log("related_map %d loaded_refs %d near %d far %d" % (rel_n, rel_loaded, rel_near, rel_far))

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
log("descs %d" % len(descs))

scene_desc = 0
shape_desc = 0
desc_near = 0
desc_far = 0
desc_other = 0
new_scene2_near = 0
new_scene2_far = 0
desc_samples = 0
for desc in descs:
    label = desc_label(desc)
    cls = desc_class(desc)
    center = desc_center(desc)
    if label == "new_scene2" or cls == "DatasmithSceneActor":
        scene_desc += 1
        if center is not None:
            log("scene_desc %s %s %.1f,%.1f,%.1f" % (label, cls, center.x, center.y, center.z))
        continue
    if not label.startswith("Shape"):
        continue
    shape_desc += 1
    if center is None:
        continue
    near = dist(center, HANDLE) <= NEAR_R
    far = dist(center, FAR) <= FAR_R
    if near:
        desc_near += 1
        new_scene2_near += 1
    elif far:
        desc_far += 1
        new_scene2_far += 1
    else:
        desc_other += 1
    if desc_samples < 8 and (near or far):
        log("desc_shape %s %.1f,%.1f,%.1f" % (label, center.x, center.y, center.z))
        desc_samples += 1

log("scene_desc %d shape_desc %d desc_near %d desc_far %d desc_other %d" % (
    scene_desc, shape_desc, desc_near, desc_far, desc_other
))
log("DONE")
