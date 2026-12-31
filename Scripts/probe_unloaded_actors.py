# -*- coding: utf-8 -*-
"""Read-only count of loaded vs World Partition unloaded actors."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_unloaded_actors_status.txt"


def log(msg):
    unreal.log("PROBE_UNLOAD " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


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


def desc_loaded(desc):
    for name in ("is_loaded", "loaded"):
        try:
            value = getattr(desc, name)
            if callable(value):
                value = value()
            return bool(value)
        except Exception:
            pass
    try:
        actor = desc.get_actor()
        return actor is not None
    except Exception:
        return None


open(STATUS, "w", encoding="utf-8").write("")
log("begin")
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f rot p=%.1f y=%.1f" % (cam.x, cam.y, cam.z, rot.pitch, rot.yaw))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
log("loaded_actors %d" % len(actors))
loaded_shape = 0
loaded_scene = 0
loaded_other = 0
scene_found = False
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
    except Exception:
        loaded_other += 1
        continue
    if cls == "DatasmithSceneActor" and label == "new_scene2":
        scene_found = True
        loaded_scene += 1
    elif label.startswith("Shape"):
        loaded_shape += 1
    else:
        loaded_other += 1
log("loaded_shape %d loaded_scene %d loaded_other %d scene_found %s" % (
    loaded_shape, loaded_scene, loaded_other, scene_found
))

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
log("descs %d" % len(descs))

shape_desc = 0
scene_desc = 0
other_desc = 0
loaded_true = 0
loaded_false = 0
loaded_unknown = 0
shape_loaded_desc = 0
shape_unloaded_desc = 0
samples_unloaded = 0
for desc in descs:
    label = desc_label(desc)
    cls = desc_class(desc)
    if label == "new_scene2" or cls == "DatasmithSceneActor":
        scene_desc += 1
    elif label.startswith("Shape"):
        shape_desc += 1
    else:
        other_desc += 1
    state = desc_loaded(desc)
    if state is True:
        loaded_true += 1
        if label.startswith("Shape"):
            shape_loaded_desc += 1
    elif state is False:
        loaded_false += 1
        if label.startswith("Shape"):
            shape_unloaded_desc += 1
        if samples_unloaded < 8:
            log("unloaded_sample %s %s" % (cls, label))
            samples_unloaded += 1
    else:
        loaded_unknown += 1

log("desc_shape %d desc_scene %d desc_other %d" % (shape_desc, scene_desc, other_desc))
log("desc_loaded_true %d desc_loaded_false %d desc_loaded_unknown %d" % (
    loaded_true, loaded_false, loaded_unknown
))
log("shape_desc_loaded %d shape_desc_unloaded %d" % (shape_loaded_desc, shape_unloaded_desc))
log("unloaded_estimate %d" % max(0, len(descs) - len(actors)))
log("DONE")
