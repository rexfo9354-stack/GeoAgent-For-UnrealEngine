# -*- coding: utf-8 -*-
"""Count currently loaded city building actors."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_loaded_buildings_now.txt"


def log(msg):
    unreal.log("LOADED_BLDG " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("world %s" % (world.get_path_name() if world else "none"))
log("camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
mesh = 0
root = 0
hidden_mesh = 0
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
    except Exception:
        continue
    if label.startswith("Shape") and label.endswith("_Root"):
        root += 1
    elif label.startswith("Shape") and cls == "StaticMeshActor":
        mesh += 1
        try:
            if actor.is_hidden_ed() or actor.is_temporarily_hidden_in_editor():
                hidden_mesh += 1
        except Exception:
            pass
log("loaded_actors %d loaded_shape_mesh %d loaded_shape_root %d hidden_mesh %d" % (
    len(actors), mesh, root, hidden_mesh
))

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
desc_mesh = 0
desc_root = 0
for desc in descs:
    label = str(desc.label or "")
    cls = desc.native_class.get_name() if desc.native_class else ""
    if label.startswith("Shape") and label.endswith("_Root"):
        desc_root += 1
    elif label.startswith("Shape") and cls == "StaticMeshActor":
        desc_mesh += 1
log("desc_shape_mesh %d desc_shape_root %d descs %d" % (desc_mesh, desc_root, len(descs)))
log("DONE")
