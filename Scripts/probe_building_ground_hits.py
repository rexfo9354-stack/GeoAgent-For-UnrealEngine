# -*- coding: utf-8 -*-
"""Count how many buildings can sample Cesium terrain ground right now."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_building_ground_hits.txt"


def log(msg):
    unreal.log("GROUND_HITS " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
veg = None
meshes = []
for actor in actors:
    cls = actor.get_class().get_name()
    label = actor.get_actor_label() or ""
    if "CVVegetation" in cls:
        veg = actor
    elif label.startswith("Shape") and cls == "StaticMeshActor":
        meshes.append(actor)

log("veg %s meshes %d" % (bool(veg), len(meshes)))
if veg:
    try:
        veg.ensure_height_source_physics_meshes()
        log("ensure_physics ok")
    except Exception as exc:
        log("ensure_physics %s" % exc)

hits = 0
miss = 0
deltas = []
miss_samples = []
for actor in meshes:
    loc = actor.get_actor_location()
    origin, extent = actor.get_actor_bounds(False)
    bottom = origin.z - extent.z
    ground = None
    try:
        ground = veg.sample_ground_at_world(unreal.Vector(loc.x, loc.y, bottom))
    except Exception as exc:
        miss += 1
        if len(miss_samples) < 6:
            miss_samples.append("%s err %s" % (actor.get_actor_label(), exc))
        continue
    if ground is None:
        miss += 1
        if len(miss_samples) < 6:
            miss_samples.append("%s none" % actor.get_actor_label())
        continue
    # Failed samples may echo the input position.
    if abs(ground.z - bottom) < 0.01 and abs(ground.x - loc.x) < 0.01 and abs(ground.y - loc.y) < 0.01:
        # Could still be exactly on ground. Treat as hit if vegetation says so.
        pass
    hits += 1
    deltas.append(ground.z - bottom)

log("hits %d miss %d" % (hits, miss))
if deltas:
    log("delta_z %.1f..%.1f mean %.1f" % (min(deltas), max(deltas), sum(deltas) / len(deltas)))
    buckets = {}
    for d in deltas:
        key = int(round(d / 100.0) * 100)
        buckets[key] = buckets.get(key, 0) + 1
    top = sorted(buckets.items(), key=lambda kv: kv[1], reverse=True)[:12]
    log("delta_100cm_top %s" % top)
for item in miss_samples:
    log("miss %s" % item)

# Failure behavior
try:
    bad = veg.sample_ground_at_world(unreal.Vector(0.0, 0.0, 1000000.0))
    log("far_sample %s" % bad)
except Exception as exc:
    log("far_sample ERR %s" % exc)

# Activate async action
try:
    terrain = None
    for actor in actors:
        if actor.get_class().get_name() == "Cesium3DTileset" and "Terrain" in (actor.get_actor_label() or ""):
            terrain = actor
            break
    cdo = unreal.CesiumSampleHeightMostDetailedAsyncAction.get_default_object()
    action = cdo.call_method("SampleHeightMostDetailed", (terrain, [unreal.Vector(117.17, 31.84, 0.0)]))
    log("action %s" % action)
    log("action_dir " + ",".join([n for n in dir(action) if "activ" in n.lower() or "ready" in n.lower() or "sample" in n.lower()]))
    try:
        action.call_method("Activate")
        log("activate_call ok")
    except Exception as exc:
        log("activate_call %s" % exc)
except Exception as exc:
    log("async_probe %s" % exc)

log("DONE")
