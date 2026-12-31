# -*- coding: utf-8 -*-
"""Read HitResult fields and try calling Cesium SampleHeight from Python."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_hitresult_and_sample_call.txt"


def log(msg):
    unreal.log("HITCALL " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))

start = unreal.Vector(cam.x, cam.y, cam.z + 50000.0)
end = unreal.Vector(cam.x, cam.y, cam.z - 200000.0)
hit = unreal.SystemLibrary.line_trace_single(
    world, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True
)
log("hit_type %s" % type(hit))
log("hit_dir " + ",".join([n for n in dir(hit) if not n.startswith("_")][:80]))
for prop in (
    "blocking_hit",
    "b_blocking_hit",
    "location",
    "impact_point",
    "normal",
    "impact_normal",
    "distance",
    "hit_actor",
    "actor",
    "component",
    "hit_component",
):
    try:
        value = hit.get_editor_property(prop)
        log("prop %s=%s" % (prop, value))
    except Exception as exc:
        log("prop %s ERR %s" % (prop, exc))
try:
    log("to_dict %s" % hit.to_dict())
except Exception as exc:
    log("to_dict ERR %s" % exc)
try:
    log("to_tuple %s" % (hit.to_tuple(),))
except Exception as exc:
    log("to_tuple ERR %s" % exc)

# Collision-enabled terrain comps near camera
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
terrain = None
georef = None
for actor in actors:
    cls = actor.get_class().get_name()
    label = actor.get_actor_label() or ""
    if cls == "Cesium3DTileset" and "Terrain" in label:
        terrain = actor
    elif cls == "CesiumGeoreference":
        georef = actor

if terrain:
    comps = terrain.get_components_by_class(unreal.PrimitiveComponent)
    shown = 0
    for comp in comps:
        try:
            if comp.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION:
                continue
            loc = comp.get_world_location()
        except Exception:
            continue
        log("coll_comp loc %.1f,%.1f,%.1f" % (loc.x, loc.y, loc.z))
        shown += 1
        if shown >= 8:
            break
    log("shown_coll_comps %d" % shown)

# Try invoke SampleHeightMostDetailed through call_method / find_object
async_cls = unreal.CesiumSampleHeightMostDetailedAsyncAction
positions = [unreal.Vector(117.19267847, 31.85329812, 0.0)]
for owner_name, owner in (("class", async_cls), ("cdo", async_cls.get_default_object())):
    for method in ("SampleHeightMostDetailed", "sample_height_most_detailed"):
        try:
            result = owner.call_method(method, (terrain, positions))
            log("call %s.%s -> %s" % (owner_name, method, result))
        except Exception as exc:
            log("call %s.%s ERR %s" % (owner_name, method, exc))

try:
    fn = unreal.find_object(None, "/Script/CesiumRuntime.CesiumSampleHeightMostDetailedAsyncAction:SampleHeightMostDetailed")
    log("find_object %s" % fn)
except Exception as exc:
    log("find_object ERR %s" % exc)

# Vegetation actor helpers
for actor in actors:
    if "Vegetation" in actor.get_class().get_name() or "CVVegetation" in actor.get_class().get_name():
        methods = [n for n in dir(actor) if "height" in n.lower() or "sample" in n.lower() or "ground" in n.lower() or "trace" in n.lower()]
        log("veg %s methods %s" % (actor.get_actor_label(), ",".join(methods)))

log("DONE")
