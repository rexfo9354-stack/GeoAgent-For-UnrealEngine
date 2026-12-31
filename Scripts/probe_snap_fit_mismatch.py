# -*- coding: utf-8 -*-
"""Compare snapped building bottoms with cached terrain samples."""
import json
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_snap_fit_mismatch.txt"
CACHE = r"D:\UrealEngie\gameBaseFatapro\Saved\snap_building_grounds.json"


def log(msg):
    unreal.log("SNAP_FIT " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")
with open(CACHE, "r", encoding="utf-8") as handle:
    cache = json.load(handle)
log("cache %d" % len(cache))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
meshes = []
for actor in actors:
    label = actor.get_actor_label() or ""
    if label.startswith("Shape") and actor.get_class().get_name() == "StaticMeshActor":
        meshes.append(actor)

bottoms = []
mismatch = []
missing = 0
for actor in meshes:
    label = actor.get_actor_label() or ""
    loc = actor.get_actor_location()
    origin, extent = actor.get_actor_bounds(False)
    bottom = origin.z - extent.z
    bottoms.append((bottom, label, loc.z, extent.z))
    if label not in cache:
        missing += 1
        continue
    err = bottom - float(cache[label])
    if abs(err) > 50.0:
        mismatch.append((abs(err), label, bottom, float(cache[label]), loc.z, err))

bottoms.sort()
log("bottom_minmax %.1f %s .. %.1f %s" % (
    bottoms[0][0], bottoms[0][1], bottoms[-1][0], bottoms[-1][1]
))
log("missing_cache %d mismatch_gt_50 %d" % (missing, len(mismatch)))
mismatch.sort(reverse=True)
for item in mismatch[:15]:
    log("mismatch %s bottom %.1f cache %.1f locz %.1f err %.1f" % (
        item[1], item[2], item[3], item[4], item[5]
    ))

for label in (
    "Shape_10000", "Shape_6734", "Shape_8366", "Shape_12801",
    "Shape_11546", "Shape_11551",
):
    actor = None
    for mesh in meshes:
        if mesh.get_actor_label() == label:
            actor = mesh
            break
    if actor is None:
        log("absent %s" % label)
        continue
    loc = actor.get_actor_location()
    origin, extent = actor.get_actor_bounds(False)
    bottom = origin.z - extent.z
    cached = cache.get(label)
    log("detail %s loc %.1f,%.1f,%.1f bottom %.1f extentz %.1f cache %s" % (
        label, loc.x, loc.y, loc.z, bottom, extent.z, cached
    ))

log("DONE")
