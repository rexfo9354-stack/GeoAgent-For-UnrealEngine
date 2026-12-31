# -*- coding: utf-8 -*-
"""Read-only restart display probe. Do not resolve related_actors."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_scene2_restart_display_status.txt"
HANDLE = unreal.Vector(90020.0, -88790.0, -24700.0)
NEAR_R = 1500000.0


def log(msg):
    unreal.log("PROBE_RESTART " + str(msg))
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
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f rot p=%.1f y=%.1f r=%.1f" % (cam.x, cam.y, cam.z, rot.pitch, rot.yaw, rot.roll))
log("camera_to_handle %.1f" % dist(cam, HANDLE))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
log("loaded %d" % len(actors))

scene = None
shape_loaded = 0
shape_mesh = 0
shape_hidden = 0
nearest = None
nearest_d = 1e30
samples = 0
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
    except Exception:
        continue
    if cls == "DatasmithSceneActor" and label == "new_scene2":
        scene = actor
    if "Ultra_Dynamic_Sky" in cls:
        try:
            log("uds_time %s" % actor.get_editor_property("time_of_day"))
        except Exception:
            pass
    if not label.startswith("Shape"):
        continue
    shape_loaded += 1
    loc = actor.get_actor_location()
    d = dist(loc, cam)
    if d < nearest_d:
        nearest_d = d
        nearest = (label, loc)
    if label.endswith("_Root"):
        continue
    try:
        if actor.is_hidden_ed() or actor.is_hidden():
            shape_hidden += 1
    except Exception:
        pass
    comp = actor.get_component_by_class(unreal.StaticMeshComponent)
    if comp is not None and comp.static_mesh is not None:
        shape_mesh += 1
        if samples < 5:
            log("mesh %s loc=%.1f,%.1f,%.1f mesh=%s" % (label, loc.x, loc.y, loc.z, comp.static_mesh.get_name()))
            samples += 1

log("loaded_shape %d mesh %d hidden %d" % (shape_loaded, shape_mesh, shape_hidden))
if nearest:
    log("nearest_loaded %s %.1f,%.1f,%.1f dist %.1f" % (nearest[0], nearest[1].x, nearest[1].y, nearest[1].z, nearest_d))

if scene is None:
    log("scene_loaded False")
else:
    loc = scene.get_actor_location()
    hidden = "?"
    try:
        hidden = scene.is_hidden_ed()
    except Exception:
        pass
    log("scene_loaded True handle %.1f,%.1f,%.1f hidden=%s" % (loc.x, loc.y, loc.z, hidden))

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
log("descs %d" % len(descs))
shape_desc = 0
near_desc = 0
loaded_guess = 0
unloaded_guess = 0
for desc in descs:
    label = desc_label(desc)
    if not label.startswith("Shape"):
        continue
    shape_desc += 1
    center = desc_center(desc)
    if center is not None and dist(center, HANDLE) <= NEAR_R:
        near_desc += 1
log("shape_desc %d near_handle %d" % (shape_desc, near_desc))

# Count loaded vs unloaded by matching loaded labels is incomplete for duplicates,
# so compare loaded actor count against desc count.
log("unloaded_estimate %d" % max(0, len(descs) + 1 - len(actors)))

try:
    wp = world.get_world_partition()
    log("world_partition %s" % wp)
except Exception as exc:
    log("world_partition %s" % exc)

log("DONE")
