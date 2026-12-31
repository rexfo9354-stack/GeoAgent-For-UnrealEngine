# -*- coding: utf-8 -*-
"""Verify every remaining city building is loaded and visible in the editor."""
import math
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\verify_all_buildings_visible.txt"


def log(msg):
    unreal.log("VERIFY_ALL_BLDG " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def dist(a, b):
    dx = a.x - b.x
    dy = a.y - b.y
    dz = a.z - b.z
    return math.sqrt(dx * dx + dy * dy + dz * dz)


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
mesh = 0
root = 0
hidden = 0
no_mesh = 0
nearest = None
nearest_d = 1e30
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
        loc = actor.get_actor_location()
    except Exception:
        continue
    if label.startswith("Shape") and label.endswith("_Root"):
        root += 1
        continue
    if not (label.startswith("Shape") and cls == "StaticMeshActor"):
        continue
    mesh += 1
    try:
        if actor.is_hidden_ed() or actor.is_temporarily_hidden_in_editor() or actor.hidden:
            hidden += 1
    except Exception:
        pass
    try:
        comp = actor.static_mesh_component
        if not comp or not comp.static_mesh:
            no_mesh += 1
        elif not comp.is_visible():
            hidden += 1
    except Exception:
        pass
    d = dist(cam, loc)
    if d < nearest_d:
        nearest_d = d
        nearest = (label, loc, d)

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

log("loaded_actors %d" % len(actors))
log("desc_mesh %d loaded_mesh %d desc_root %d loaded_root %d" % (desc_mesh, mesh, desc_root, root))
log("hidden_or_invisible_mesh %d missing_static_mesh %d" % (hidden, no_mesh))
if nearest:
    log("nearest_loaded_mesh %s %.1f,%.1f,%.1f dist %.1f" % (
        nearest[0], nearest[1].x, nearest[1].y, nearest[1].z, nearest[2]
    ))
if mesh == desc_mesh and root == desc_root and hidden == 0 and no_mesh == 0:
    log("READY all buildings visible")
else:
    log("READY incomplete")
