# -*- coding: utf-8 -*-
"""Locate currently loaded StaticMeshActors relative to the camera and city buildings."""
import math
from collections import Counter

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_loaded_static_locations.txt"


def log(msg):
    unreal.log("LOADED_LOC " + str(msg))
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
log("camera %.1f,%.1f,%.1f rot p=%.1f y=%.1f" % (cam.x, cam.y, cam.z, rot.pitch, rot.yaw))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
statics = []
shape = 0
for actor in actors:
    try:
        if actor.get_class().get_name() != "StaticMeshActor":
            continue
        label = actor.get_actor_label() or ""
        loc = actor.get_actor_location()
    except Exception:
        continue
    if label.startswith("Shape"):
        shape += 1
    statics.append((label, loc, dist(cam, loc)))

log("loaded_static %d loaded_shape_static %d" % (len(statics), shape))
if statics:
    xs = [s[1].x for s in statics]
    ys = [s[1].y for s in statics]
    zs = [s[1].z for s in statics]
    cx, cy, cz = sum(xs) / len(xs), sum(ys) / len(ys), sum(zs) / len(zs)
    log("loaded_static_center %.1f,%.1f,%.1f cam_dist %.1f" % (cx, cy, cz, dist(cam, unreal.Vector(cx, cy, cz))))
    log("loaded_static_extent x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f" % (
        min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)
    ))
    statics.sort(key=lambda row: row[2])
    log("nearest_loaded_static %s loc %.1f,%.1f,%.1f dist %.1f" % (
        statics[0][0], statics[0][1].x, statics[0][1].y, statics[0][1].z, statics[0][2]
    ))
    buckets = Counter()
    for _, loc, d in statics:
        if d <= 51200:
            buckets["<=512m"] += 1
        elif d <= 256000:
            buckets["<=2.56km"] += 1
        elif d <= 1000000:
            buckets["<=10km"] += 1
        else:
            buckets[">10km"] += 1
    log("loaded_static_dist_buckets " + str(dict(buckets)))
    for label, loc, d in statics[:8]:
        log("sample_near %s %.1f,%.1f,%.1f dist %.1f" % (label, loc.x, loc.y, loc.z, d))

# streaming sources
try:
    sources = unreal.WorldPartitionBlueprintLibrary.get_intersecting_actor_descs  # probe existence
    log("has_intersecting_api True")
except Exception:
    log("has_intersecting_api False")

log("DONE")
