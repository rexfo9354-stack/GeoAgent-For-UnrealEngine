# -*- coding: utf-8 -*-
"""Inspect raw line-trace returns and Cesium call_method height sampling."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_trace_raw_and_call_method.txt"


def log(msg):
    unreal.log("TRACE_RAW " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
terrain = None
sample = None
for actor in actors:
    cls = actor.get_class().get_name()
    label = actor.get_actor_label() or ""
    if cls == "Cesium3DTileset" and "Terrain" in label:
        terrain = actor
    elif sample is None and label.startswith("Shape") and cls == "StaticMeshActor":
        sample = actor

# collision stats
if terrain:
    comps = terrain.get_components_by_class(unreal.PrimitiveComponent)
    counts = {}
    near = 0
    for comp in comps:
        try:
            key = str(comp.get_collision_enabled())
        except Exception:
            key = "err"
        counts[key] = counts.get(key, 0) + 1
        try:
            loc = comp.get_world_location()
            if abs(loc.x - cam.x) < 50000 and abs(loc.y - cam.y) < 50000:
                near += 1
                if near <= 5:
                    origin, extent = comp.get_local_bounds() if hasattr(comp, "get_local_bounds") else (None, None)
                    log("near_comp coll=%s loc %.1f,%.1f,%.1f" % (key, loc.x, loc.y, loc.z))
        except Exception:
            pass
    log("collision_counts %s near_camera_comps %d total %d" % (counts, near, len(comps)))

points = [("camera", cam.x, cam.y)]
if sample:
    loc = sample.get_actor_location()
    points.append(("building", loc.x, loc.y))

for tag, x, y in points:
    start = unreal.Vector(x, y, cam.z + 100000.0)
    end = unreal.Vector(x, y, cam.z - 200000.0)
    hit = unreal.SystemLibrary.line_trace_single(
        world,
        start,
        end,
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
        True,
        [],
        unreal.DrawDebugTrace.NONE,
        True,
    )
    log("raw_type %s %s" % (tag, type(hit)))
    log("raw_repr %s %s" % (tag, hit))
    if isinstance(hit, tuple):
        log("tuple_len %d" % len(hit))
        for i, item in enumerate(hit):
            log("tuple_%d %s %s" % (i, type(item), item))
            if hasattr(item, "to_dict"):
                try:
                    log("tuple_%d_dict %s" % (i, item.to_dict()))
                except Exception as exc:
                    log("tuple_%d_dict_err %s" % (i, exc))

# call_method availability
if terrain:
    log("tileset_call_method %s" % hasattr(terrain, "call_method"))
    try:
        result = terrain.call_method("SampleHeightMostDetailed")
        log("call_method_noargs %s" % result)
    except Exception as exc:
        log("call_method_noargs ERR %s" % exc)

async_cls = unreal.CesiumSampleHeightMostDetailedAsyncAction
log("async_call_method %s" % hasattr(async_cls, "call_method"))
try:
    cdo = async_cls.get_default_object()
    log("async_cdo %s" % cdo)
    log("async_cdo_dir_sample " + ",".join([n for n in dir(cdo) if "sample" in n.lower() or "height" in n.lower()]))
except Exception as exc:
    log("async_cdo ERR %s" % exc)

log("DONE")
