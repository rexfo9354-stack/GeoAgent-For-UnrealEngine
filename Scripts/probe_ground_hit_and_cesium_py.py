# -*- coding: utf-8 -*-
"""Find a usable ground height source: Cesium Python API, traces, landscape."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_ground_hit_and_cesium_py.txt"


def log(msg):
    unreal.log("GROUND_SRC " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

cls = unreal.CesiumSampleHeightMostDetailedAsyncAction
log("async_dir " + ",".join([n for n in dir(cls) if not n.startswith("_")]))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
terrain = None
google = None
landscape = None
sample = None
for actor in actors:
    cls_name = actor.get_class().get_name()
    label = actor.get_actor_label() or ""
    if cls_name == "Cesium3DTileset" and "Terrain" in label:
        terrain = actor
    elif cls_name == "Cesium3DTileset":
        google = actor
    elif cls_name == "Landscape":
        landscape = actor
    elif sample is None and label.startswith("Shape") and cls_name == "StaticMeshActor":
        sample = actor

if terrain:
    comps = terrain.get_components_by_class(unreal.PrimitiveComponent)
    log("terrain_prim_comps %d" % len(comps))
    coll = 0
    for comp in comps[:20]:
        try:
            enabled = str(comp.get_collision_enabled())
        except Exception:
            enabled = "?"
        log("terrain_comp %s coll=%s" % (comp.get_class().get_name(), enabled))
    for comp in comps:
        try:
            if str(comp.get_collision_enabled()) != "NoCollision":
                coll += 1
        except Exception:
            pass
    log("terrain_colliding_comps %d" % coll)

if landscape:
    try:
        comps = landscape.get_components_by_class(unreal.ActorComponent)
        log("landscape_comps %d" % len(comps))
        kinds = {}
        for comp in comps:
            name = comp.get_class().get_name()
            kinds[name] = kinds.get(name, 0) + 1
        log("landscape_comp_kinds %s" % kinds)
    except Exception as exc:
        log("landscape_comps %s" % exc)

# traces at one building and at georef origin
points = []
if sample:
    loc = sample.get_actor_location()
    points.append(("building", loc.x, loc.y))
points.append(("origin", 0.0, 0.0))
points.append(("camera_xy", 165180.4, -99421.9))

channels = []
for name in (
    "TRACE_TYPE_QUERY1",
    "TRACE_TYPE_QUERY2",
    "TRACE_TYPE_QUERY3",
):
    if hasattr(unreal.TraceTypeQuery, name):
        channels.append((name, getattr(unreal.TraceTypeQuery, name)))

for tag, x, y in points:
    for cname, channel in channels:
        start = unreal.Vector(x, y, 200000.0)
        end = unreal.Vector(x, y, -200000.0)
        try:
            hit = unreal.SystemLibrary.line_trace_single(
                world, start, end, channel, True, [], unreal.DrawDebugTrace.NONE, True
            )
        except Exception as exc:
            log("trace %s %s ERR %s" % (tag, cname, exc))
            continue
        hit_result = hit[1] if isinstance(hit, tuple) else hit
        blocking = hit[0] if isinstance(hit, tuple) else None
        try:
            if blocking is None:
                blocking = bool(hit_result.blocking_hit)
        except Exception:
            blocking = None
        loc = None
        actor_name = ""
        try:
            loc = hit_result.location
        except Exception:
            try:
                loc = hit_result.impact_point
            except Exception:
                pass
        try:
            actor = hit_result.get_actor()
            if actor:
                actor_name = "%s/%s" % (actor.get_class().get_name(), actor.get_actor_label())
        except Exception:
            pass
        if loc is not None and blocking:
            log("trace %s %s hit z=%.1f actor=%s" % (tag, cname, loc.z, actor_name))
        else:
            log("trace %s %s miss blocking=%s actor=%s" % (tag, cname, blocking, actor_name))

log("DONE")
