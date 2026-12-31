# -*- coding: utf-8 -*-
"""Diagnose why remaining city buildings stay unloaded after duplicate deletion."""
import json
import math
from collections import Counter

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_remaining_buildings_unloaded.txt"


def log(msg):
    unreal.log("REMAIN_UNLOADED " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def dist(a, b):
    dx = a.x - b.x
    dy = a.y - b.y
    dz = a.z - b.z
    return math.sqrt(dx * dx + dy * dy + dz * dz)


def center_of(desc):
    bounds = desc.bounds
    mn = bounds.min
    mx = bounds.max
    return unreal.Vector(
        (mn.x + mx.x) * 0.5,
        (mn.y + mx.y) * 0.5,
        (mn.z + mx.z) * 0.5,
    )


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("world %s" % (world.get_path_name() if world else "none"))
log("camera %.1f,%.1f,%.1f rot p=%.1f y=%.1f" % (cam.x, cam.y, cam.z, rot.pitch, rot.yaw))

# World partition object and editor streaming flags
wp = None
for attr in ("get_world_partition", "world_partition"):
    try:
        value = getattr(world, attr)
        wp = value() if callable(value) else value
        log("wp_attr %s %s" % (attr, wp))
    except Exception as exc:
        log("wp_attr %s ERR %s" % (attr, exc))

try:
    ws = world.get_world_settings()
    log("world_settings %s" % ws.get_class().get_name())
    for prop in (
        "world_partition",
        "enable_world_partition_streaming",
        "b_enable_world_partition_streaming",
        "navigation_system_config",
    ):
        try:
            log("ws %s=%s" % (prop, ws.get_editor_property(prop)))
        except Exception as exc:
            log("ws %s ERR %s" % (prop, exc))
except Exception as exc:
    log("world_settings %s" % exc)

if wp:
    for prop in (
        "enable_streaming",
        "b_enable_streaming",
        "streaming_policy",
        "runtime_hash",
        "editor_hash",
        "default_world_partition_hlod",
    ):
        try:
            log("wp %s=%s" % (prop, wp.get_editor_property(prop)))
        except Exception as exc:
            log("wp %s ERR %s" % (prop, exc))

# Streaming-related console variables
for name in (
    "wp.Runtime.EnableStreaming",
    "wp.Runtime.EnableServerStreaming",
    "wp.Runtime.OverrideRuntimeSpatialHashLoadingRange",
    "wp.Runtime.RuntimeSpatialHashCellToSourceAngleContributionToCellImportance",
    "wp.Editor.LoadingRangeScale",
    "wp.Editor.EnableStreamingInEditor",
    "wp.Runtime.HashSet.ShowDebugDisplay",
):
    try:
        log("cvar %s=%s" % (name, unreal.SystemLibrary.get_console_variable_float_value(name)))
    except Exception as exc:
        log("cvar %s ERR %s" % (name, exc))
    try:
        log("cvar_int %s=%s" % (name, unreal.SystemLibrary.get_console_variable_int_value(name)))
    except Exception as exc:
        log("cvar_int %s ERR %s" % (name, exc))

# Loaded actors
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
cls_counts = Counter()
loaded_shape_mesh = []
loaded_shape_root = 0
loaded_static = []
spatial_loaded = 0
nonspatial_loaded = 0
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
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
    elif spatially is False:
        nonspatial_loaded += 1
    if label.startswith("Shape") and label.endswith("_Root"):
        loaded_shape_root += 1
    elif label.startswith("Shape") and cls == "StaticMeshActor":
        loaded_shape_mesh.append((label, loc, dist(cam, loc)))
    elif cls == "StaticMeshActor":
        loaded_static.append((label, loc, dist(cam, loc)))

log("loaded_actors %d spatial %d nonspatial %d" % (len(actors), spatial_loaded, nonspatial_loaded))
log("loaded_shape_mesh %d loaded_shape_root %d loaded_other_static %d" % (
    len(loaded_shape_mesh), loaded_shape_root, len(loaded_static)
))
log("loaded_classes " + str(cls_counts.most_common(12)))

if loaded_shape_mesh:
    loaded_shape_mesh.sort(key=lambda row: row[2])
    log("nearest_loaded_shape %s %.1f,%.1f,%.1f dist %.1f" % (
        loaded_shape_mesh[0][0],
        loaded_shape_mesh[0][1].x,
        loaded_shape_mesh[0][1].y,
        loaded_shape_mesh[0][1].z,
        loaded_shape_mesh[0][2],
    ))
if loaded_static:
    sx = sum(row[1].x for row in loaded_static) / len(loaded_static)
    sy = sum(row[1].y for row in loaded_static) / len(loaded_static)
    sz = sum(row[1].z for row in loaded_static) / len(loaded_static)
    loaded_static.sort(key=lambda row: row[2])
    log("loaded_other_static_center %.1f,%.1f,%.1f cam_dist %.1f" % (sx, sy, sz, dist(cam, unreal.Vector(sx, sy, sz))))
    log("nearest_loaded_other_static %s %.1f,%.1f,%.1f dist %.1f" % (
        loaded_static[0][0], loaded_static[0][1].x, loaded_static[0][1].y, loaded_static[0][1].z, loaded_static[0][2]
    ))

# Remaining building descriptors
result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
log("descs %d" % len(descs))

meshes = []
spatial_true = 0
spatial_false = 0
nearest = None
nearest_d = 1e30
ranges = [25600, 51200, 76800, 128000, 256000, 512000, 1000000]
in_range = {r: 0 for r in ranges}
high = []
low = []
for desc in descs:
    label = str(desc.label or "")
    cls = desc.native_class.get_name() if desc.native_class else ""
    if not (label.startswith("Shape") and cls == "StaticMeshActor" and not label.endswith("_Root")):
        continue
    c = center_of(desc)
    meshes.append((label, c, desc))
    d = dist(cam, c)
    if d < nearest_d:
        nearest_d = d
        nearest = (label, c, d)
    for r in ranges:
        if d <= r:
            in_range[r] += 1
    if c.z > -10000:
        high.append(c)
    else:
        low.append(c)
    try:
        spatially = bool(desc.is_spatially_loaded)
    except Exception:
        spatially = None
    if spatially is True:
        spatial_true += 1
    elif spatially is False:
        spatial_false += 1

log("shape_mesh_descs %d spatially_true %d spatially_false %d" % (len(meshes), spatial_true, spatial_false))
if nearest:
    log("nearest_mesh %s loc %.1f,%.1f,%.1f dist %.1f" % (
        nearest[0], nearest[1].x, nearest[1].y, nearest[1].z, nearest[2]
    ))
log("in_range_counts " + json.dumps({str(k): in_range[k] for k in ranges}))
log("mesh_high %d mesh_low %d" % (len(high), len(low)))
if high:
    hx = sum(c.x for c in high) / len(high)
    hy = sum(c.y for c in high) / len(high)
    hz = sum(c.z for c in high) / len(high)
    log("high_cluster_center %.1f,%.1f,%.1f cam_dist %.1f" % (
        hx, hy, hz, dist(cam, unreal.Vector(hx, hy, hz))
    ))
if low:
    lx = sum(c.x for c in low) / len(low)
    ly = sum(c.y for c in low) / len(low)
    lz = sum(c.z for c in low) / len(low)
    log("low_cluster_center %.1f,%.1f,%.1f cam_dist %.1f" % (
        lx, ly, lz, dist(cam, unreal.Vector(lx, ly, lz))
    ))

# Anchors that may act as streaming sources
for actor in actors:
    try:
        cls = actor.get_class().get_name()
        label = actor.get_actor_label() or ""
    except Exception:
        continue
    if cls in ("PlayerStart", "CesiumGeoreference", "WorldPartitionMiniMap", "WorldSettings") or "Streaming" in cls:
        loc = actor.get_actor_location()
        log("anchor %s %s %.1f,%.1f,%.1f cam_dist %.1f" % (cls, label, loc.x, loc.y, loc.z, dist(cam, loc)))

# Is the nearest remaining building actually loaded?
if nearest:
    found = False
    for actor in actors:
        try:
            if (actor.get_actor_label() or "") == nearest[0]:
                found = True
                loc = actor.get_actor_location()
                log("nearest_mesh_actor_loaded %.1f,%.1f,%.1f" % (loc.x, loc.y, loc.z))
                break
        except Exception:
            continue
    log("nearest_mesh_loaded %s" % found)

# Editor streaming source API if present
for owner_name, owner in (("world", world), ("wp", wp)):
    if not owner:
        continue
    for name in dir(owner):
        lower = name.lower()
        if "stream" in lower or "loading_range" in lower or "loaded_region" in lower:
            log("api %s.%s" % (owner_name, name))

log("DONE")
