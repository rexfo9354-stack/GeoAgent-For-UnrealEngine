# -*- coding: utf-8 -*-
"""Check the six retried buildings against nearby snapped neighbors."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_six_building_fit.txt"
LABELS = [
    "Shape_11546",
    "Shape_11551",
    "Shape_11553",
    "Shape_11554",
    "Shape_11555",
    "Shape_11556",
]


def log(msg):
    unreal.log("SIX_FIT " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
meshes = []
by_label = {}
for actor in actors:
    label = actor.get_actor_label() or ""
    if label.startswith("Shape") and actor.get_class().get_name() == "StaticMeshActor":
        meshes.append(actor)
        by_label[label] = actor

for label in LABELS:
    actor = by_label.get(label)
    if not actor:
        log("absent %s" % label)
        continue
    loc = actor.get_actor_location()
    origin, extent = actor.get_actor_bounds(False)
    bottom = origin.z - extent.z
    nearest = None
    for other in meshes:
        olabel = other.get_actor_label() or ""
        if olabel in LABELS:
            continue
        oloc = other.get_actor_location()
        dist = ((oloc.x - loc.x) ** 2 + (oloc.y - loc.y) ** 2) ** 0.5
        if nearest is None or dist < nearest[0]:
            oorigin, oextent = other.get_actor_bounds(False)
            nearest = (dist, olabel, oorigin.z - oextent.z)
    log("six %s loc %.1f,%.1f,%.1f bottom %.1f nearest %s dist %.1f bottom %.1f" % (
        label, loc.x, loc.y, loc.z, bottom, nearest[1], nearest[0], nearest[2]
    ))
log("DONE")
