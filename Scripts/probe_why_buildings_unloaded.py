# -*- coding: utf-8 -*-
"""Explain why city building actors are unloaded in the current editor session."""
import json
import math
from collections import Counter

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_why_buildings_unloaded.txt"


def log(msg):
    unreal.log("WHY_UNLOADED " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def center_of(desc):
    bounds = desc.bounds
    mn = bounds.min
    mx = bounds.max
    return unreal.Vector(
        (mn.x + mx.x) * 0.5,
        (mn.y + mx.y) * 0.5,
        (mn.z + mx.z) * 0.5,
    )


def dist(a, b):
    dx = a.x - b.x
    dy = a.y - b.y
    dz = a.z - b.z
    return math.sqrt(dx * dx + dy * dy + dz * dz)


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
log("world %s" % (world.get_path_name() if world else "none"))

cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f rot p=%.1f y=%.1f" % (cam.x, cam.y, cam.z, rot.pitch, rot.yaw))

# Data layers
try:
    layers = unreal.get_editor_subsystem(unreal.DataLayerEditorSubsystem).get_all_data_layers()
    log("data_layers %d" % len(layers))
    for layer in layers:
        loaded = None
        visible = None
        try:
            loaded = bool(layer.get_editor_property("is_loaded_in_editor"))
        except Exception as exc:
            loaded = "err:%s" % exc
        try:
            visible = bool(layer.is_visible())
        except Exception:
            try:
                visible = bool(layer.get_editor_property("is_visible"))
            except Exception as exc:
                visible = "err:%s" % exc
        log("layer %s loaded=%s visible=%s" % (layer.get_name(), loaded, visible))
except Exception as exc:
    log("data_layers %s" % exc)

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
loaded_shape_mesh = 0
loaded_shape_root = 0
loaded_scene = 0
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
    except Exception:
        continue
    if cls == "DatasmithSceneActor" and "new_scene2" in label:
        loaded_scene += 1
        loc = actor.get_actor_location()
        log("scene_loaded %s loc %.1f,%.1f,%.1f" % (label, loc.x, loc.y, loc.z))
    elif label.startswith("Shape") and label.endswith("_Root"):
        loaded_shape_root += 1
    elif label.startswith("Shape") and cls == "StaticMeshActor":
        loaded_shape_mesh += 1
log("loaded_actors %d loaded_shape_mesh %d loaded_shape_root %d loaded_scene %d" % (
    len(actors), loaded_shape_mesh, loaded_shape_root, loaded_scene
))

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
log("descs %d" % len(descs))

meshes = []
spatial_true = 0
spatial_false = 0
spatial_unknown = 0
minx = miny = minz = 1e30
maxx = maxy = maxz = -1e30
sumx = sumy = sumz = 0.0
nearest = None
nearest_d = 1e30
ranges = [25600, 51200, 76800, 128000, 256000, 512000, 1000000, 2000000]
in_range = {r: 0 for r in ranges}

for desc in descs:
    label = str(desc.label or "")
    cls = desc.native_class.get_name() if desc.native_class else ""
    if not (label.startswith("Shape") and cls == "StaticMeshActor" and not label.endswith("_Root")):
        continue
    c = center_of(desc)
    meshes.append(c)
    minx, miny, minz = min(minx, c.x), min(miny, c.y), min(minz, c.z)
    maxx, maxy, maxz = max(maxx, c.x), max(maxy, c.y), max(maxz, c.z)
    sumx += c.x
    sumy += c.y
    sumz += c.z
    d = dist(cam, c)
    if d < nearest_d:
        nearest_d = d
        nearest = (label, c, d)
    for r in ranges:
        if d <= r:
            in_range[r] += 1
    spatially = None
    try:
        spatially = bool(desc.is_spatially_loaded)
    except Exception:
        try:
            spatially = bool(desc.get_editor_property("is_spatially_loaded"))
        except Exception:
            spatially = None
    if spatially is True:
        spatial_true += 1
    elif spatially is False:
        spatial_false += 1
    else:
        spatial_unknown += 1

n = len(meshes)
log("shape_mesh_descs %d spatially_true %d spatially_false %d spatially_unknown %d" % (
    n, spatial_true, spatial_false, spatial_unknown
))
if n:
    cx, cy, cz = sumx / n, sumy / n, sumz / n
    log("mesh_center %.1f,%.1f,%.1f" % (cx, cy, cz))
    log("mesh_extent x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f" % (minx, maxx, miny, maxy, minz, maxz))
    log("camera_to_mesh_center %.1f" % dist(cam, unreal.Vector(cx, cy, cz)))
    if nearest:
        log("nearest_mesh %s loc %.1f,%.1f,%.1f dist %.1f" % (
            nearest[0], nearest[1].x, nearest[1].y, nearest[1].z, nearest[2]
        ))
    log("in_range_counts " + json.dumps({str(k): in_range[k] for k in ranges}))

    # two clusters by Z band
    high = [c for c in meshes if c.z > -10000]
    low = [c for c in meshes if c.z <= -10000]
    log("mesh_z_gt_-100m %d mesh_z_le_-100m %d" % (len(high), len(low)))
    if high:
        hx = sum(c.x for c in high) / len(high)
        hy = sum(c.y for c in high) / len(high)
        hz = sum(c.z for c in high) / len(high)
        log("high_cluster_center %.1f,%.1f,%.1f cam_dist %.1f" % (hx, hy, hz, dist(cam, unreal.Vector(hx, hy, hz))))
    if low:
        lx = sum(c.x for c in low) / len(low)
        ly = sum(c.y for c in low) / len(low)
        lz = sum(c.z for c in low) / len(low)
        log("low_cluster_center %.1f,%.1f,%.1f cam_dist %.1f" % (lx, ly, lz, dist(cam, unreal.Vector(lx, ly, lz))))

# World partition editor streaming CVars if available
for cmd in (
    "wp.Runtime.EnableServerStreaming",
    "wp.Runtime.OverrideRuntimeSpatialHashLoadingRange",
):
    try:
        value = unreal.SystemLibrary.get_console_variable_float_value(cmd)
        log("cvar %s %s" % (cmd, value))
    except Exception as exc:
        log("cvar %s %s" % (cmd, exc))

log("DONE")
