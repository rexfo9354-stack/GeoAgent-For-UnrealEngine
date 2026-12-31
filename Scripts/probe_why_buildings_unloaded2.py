# -*- coding: utf-8 -*-
"""Check whether nearby World Partition cells and non-building actors are loaded."""
import math
from collections import Counter

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_why_buildings_unloaded2.txt"


def log(msg):
    unreal.log("WHY_UNLOADED2 " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def dist(a, b):
    dx = a.x - b.x
    dy = a.y - b.y
    dz = a.z - b.z
    return math.sqrt(dx * dx + dy * dy + dz * dz)


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))

# World settings / partition
try:
    ws = world.get_world_settings()
    for prop in (
        "enable_world_partition_streaming",
        "b_enable_world_partition_streaming",
        "enable_streaming",
    ):
        try:
            log("worldsettings %s=%s" % (prop, ws.get_editor_property(prop)))
        except Exception as exc:
            log("worldsettings %s ERR %s" % (prop, exc))
except Exception as exc:
    log("worldsettings %s" % exc)

wp = None
for getter in ("get_world_partition",):
    fn = getattr(world, getter, None)
    if callable(fn):
        try:
            wp = fn()
        except Exception as exc:
            log("worldpartition getter %s" % exc)
log("world_partition %s" % wp)
if wp:
    for prop in (
        "enable_streaming",
        "b_enable_streaming",
        "runtime_hash",
        "editor_hash",
    ):
        try:
            log("wp %s=%s" % (prop, wp.get_editor_property(prop)))
        except Exception as exc:
            log("wp %s ERR %s" % (prop, exc))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
cls_counts = Counter()
spatial_loaded = 0
nonspatial_loaded = 0
near_loaded = 0
for actor in actors:
    try:
        cls = actor.get_class().get_name()
        loc = actor.get_actor_location()
    except Exception:
        continue
    cls_counts[cls] += 1
    try:
        spatially = bool(actor.get_editor_property("is_spatially_loaded"))
    except Exception:
        spatially = None
    if spatially is True:
        spatial_loaded += 1
        if dist(cam, loc) <= 51200:
            near_loaded += 1
    elif spatially is False:
        nonspatial_loaded += 1
log("loaded_actors %d spatial %d nonspatial %d spatial_within_512m %d" % (
    len(actors), spatial_loaded, nonspatial_loaded, near_loaded
))
log("loaded_classes " + str(cls_counts.most_common(15)))

# descriptors: spatially loaded static meshes near camera, including non-Shape
result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
near_desc = 0
near_shape = 0
near_other_static = 0
always_loaded_desc = 0
spatial_desc = 0
for desc in descs:
    try:
        spatially = bool(desc.is_spatially_loaded)
    except Exception:
        spatially = True
    if spatially:
        spatial_desc += 1
    else:
        always_loaded_desc += 1
    bounds = desc.bounds
    c = unreal.Vector(
        (bounds.min.x + bounds.max.x) * 0.5,
        (bounds.min.y + bounds.max.y) * 0.5,
        (bounds.min.z + bounds.max.z) * 0.5,
    )
    if dist(cam, c) > 51200:
        continue
    near_desc += 1
    label = str(desc.label or "")
    cls = desc.native_class.get_name() if desc.native_class else ""
    if label.startswith("Shape") and cls == "StaticMeshActor":
        near_shape += 1
    elif cls == "StaticMeshActor":
        near_other_static += 1
log("desc spatial %d always_loaded %d" % (spatial_desc, always_loaded_desc))
log("near_512m desc %d shape_mesh %d other_static %d" % (near_desc, near_shape, near_other_static))

# Is Shape_8478 actually present as a loaded actor?
found = False
for actor in actors:
    try:
        if (actor.get_actor_label() or "") == "Shape_8478":
            found = True
            loc = actor.get_actor_location()
            log("loaded Shape_8478 %.1f,%.1f,%.1f" % (loc.x, loc.y, loc.z))
            break
    except Exception:
        continue
log("shape_8478_loaded %s" % found)
log("DONE")
