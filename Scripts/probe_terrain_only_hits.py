# -*- coding: utf-8 -*-
"""Trace Cesium World Terrain under buildings while ignoring building meshes."""
from collections import Counter

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_terrain_only_hits.txt"


def log(msg):
    unreal.log("TERRAIN_HIT " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def parse_hit(hit):
    data = hit.to_tuple()
    blocking = bool(data[0])
    impact = data[5]
    actor = data[9]
    return blocking, impact, actor


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
meshes = []
ignore = []
terrain = None
google = None
for actor in actors:
    cls = actor.get_class().get_name()
    label = actor.get_actor_label() or ""
    if cls == "Cesium3DTileset" and "Terrain" in label:
        terrain = actor
    elif cls == "Cesium3DTileset":
        google = actor
        ignore.append(actor)
    elif label.startswith("Shape"):
        ignore.append(actor)
        if cls == "StaticMeshActor" and not label.endswith("_Root"):
            meshes.append(actor)

log("meshes %d ignore %d terrain %s google %s" % (len(meshes), len(ignore), bool(terrain), bool(google)))

hits = 0
miss = 0
wrong = 0
deltas = []
miss_samples = []
wrong_samples = []
samples = []
for actor in meshes:
    loc = actor.get_actor_location()
    origin, extent = actor.get_actor_bounds(False)
    bottom = origin.z - extent.z
    start = unreal.Vector(loc.x, loc.y, bottom + 200000.0)
    end = unreal.Vector(loc.x, loc.y, bottom - 200000.0)
    hit = unreal.SystemLibrary.line_trace_single(
        world,
        start,
        end,
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
        True,
        ignore,
        unreal.DrawDebugTrace.NONE,
        True,
    )
    blocking, impact, hit_actor = parse_hit(hit)
    if not blocking or hit_actor is None:
        miss += 1
        if len(miss_samples) < 6:
            miss_samples.append(actor.get_actor_label())
        continue
    hit_cls = hit_actor.get_class().get_name()
    hit_label = hit_actor.get_actor_label() or ""
    if hit_actor != terrain and "Terrain" not in hit_label:
        wrong += 1
        if len(wrong_samples) < 6:
            wrong_samples.append("%s -> %s/%s z=%.1f" % (
                actor.get_actor_label(), hit_cls, hit_label, impact.z
            ))
        continue
    hits += 1
    delta = impact.z - bottom
    deltas.append(delta)
    if len(samples) < 8:
        samples.append("%s bottom %.1f terrain %.1f delta %.1f height %.1f" % (
            actor.get_actor_label(), bottom, impact.z, delta, extent.z * 2.0
        ))

log("terrain_hits %d miss %d wrong_actor %d" % (hits, miss, wrong))
if deltas:
    log("delta_z %.1f..%.1f mean %.1f" % (min(deltas), max(deltas), sum(deltas) / len(deltas)))
    buckets = Counter(int(round(d / 100.0) * 100) for d in deltas)
    log("delta_100cm_top %s" % buckets.most_common(12))
    terrain_z = [d for d in deltas]
    log("abs_delta_gt_50m %d abs_delta_gt_100m %d" % (
        sum(1 for d in deltas if abs(d) > 5000),
        sum(1 for d in deltas if abs(d) > 10000),
    ))
for item in samples:
    log("sample %s" % item)
for item in miss_samples:
    log("miss %s" % item)
for item in wrong_samples:
    log("wrong %s" % item)
log("DONE")
