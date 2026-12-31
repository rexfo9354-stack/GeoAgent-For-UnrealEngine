# -*- coding: utf-8 -*-
"""Sample terrain traces under buildings, ignoring building actors."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_terrain_hit_sample.txt"


def log(msg):
    unreal.log("TERRAIN_S " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def parse_hit(hit):
    if hit is None:
        return False, None, None
    data = hit.to_tuple()
    return bool(data[0]), data[5], data[9]


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
meshes = []
ignore = []
terrain = None
for actor in actors:
    cls = actor.get_class().get_name()
    label = actor.get_actor_label() or ""
    if cls == "Cesium3DTileset" and "Terrain" in label:
        terrain = actor
    elif cls == "Cesium3DTileset":
        ignore.append(actor)
    elif label.startswith("Shape"):
        ignore.append(actor)
        if cls == "StaticMeshActor" and not label.endswith("_Root"):
            meshes.append(actor)

ordered = sorted(meshes, key=lambda a: (a.get_actor_location().x, a.get_actor_location().y))
picks = []
if ordered:
    step = max(1, len(ordered) // 12)
    picks = ordered[::step][:12]

hits = 0
for actor in picks:
    loc = actor.get_actor_location()
    origin, extent = actor.get_actor_bounds(False)
    bottom = origin.z - extent.z
    start = unreal.Vector(loc.x, loc.y, bottom + 200000.0)
    end = unreal.Vector(loc.x, loc.y, bottom - 200000.0)
    hit = unreal.SystemLibrary.line_trace_single(
        world, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, ignore, unreal.DrawDebugTrace.NONE, True
    )
    blocking, impact, hit_actor = parse_hit(hit)
    if not blocking or impact is None:
        log("miss %s bottom %.1f hit_none=%s" % (actor.get_actor_label(), bottom, hit is None))
        continue
    label = ""
    cls = ""
    try:
        label = hit_actor.get_actor_label() or ""
        cls = hit_actor.get_class().get_name()
    except Exception:
        pass
    hits += 1
    log("hit %s bottom %.1f height %.1f terrain_z %.1f delta %.1f actor %s/%s" % (
        actor.get_actor_label(), bottom, extent.z * 2.0, impact.z, impact.z - bottom, cls, label
    ))

log("sample_hits %d/%d" % (hits, len(picks)))
log("DONE")
