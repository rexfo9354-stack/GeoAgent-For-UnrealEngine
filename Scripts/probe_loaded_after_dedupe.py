# -*- coding: utf-8 -*-
"""Check whether remaining buildings are loaded after same-coordinate dedupe."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_loaded_after_dedupe.txt"


def log(msg):
    unreal.log("PROBE_LOAD_DEDUPE " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
shape_mesh = 0
shape_root = 0
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
    except Exception:
        continue
    if label.startswith("Shape") and label.endswith("_Root"):
        shape_root += 1
    elif label.startswith("Shape") and cls == "StaticMeshActor":
        shape_mesh += 1
log("loaded_actors %d loaded_shape_mesh %d loaded_shape_root %d" % (
    len(actors), shape_mesh, shape_root
))

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
desc_mesh = 0
desc_root = 0
for desc in descs:
    label = str(desc.label or "")
    cls = desc.native_class.get_name() if desc.native_class else ""
    if label.startswith("Shape") and (label.endswith("_Root") or cls == "Actor"):
        desc_root += 1
    elif label.startswith("Shape") and cls == "StaticMeshActor":
        desc_mesh += 1
log("descs %d desc_shape_mesh %d desc_shape_root %d" % (len(descs), desc_mesh, desc_root))
log("DONE")
