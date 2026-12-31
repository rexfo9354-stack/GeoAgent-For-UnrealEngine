# -*- coding: utf-8 -*-
"""Compare vegetation ground sampling and Cesium async height sampling."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_sample_ground_methods.txt"
STATE = {"done": False, "action": None}


def log(msg):
    unreal.log("SAMPLE_M " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def on_sampled(result, warnings):
    try:
        log("async_count %d warnings %d" % (len(result), len(warnings)))
        for warning in list(warnings)[:6]:
            log("warning %s" % warning)
        georef = STATE.get("georef")
        for item in result:
            llh = item.longitude_latitude_height
            ok = bool(item.sample_success)
            pos = georef.transform_longitude_latitude_height_to_unreal(llh)
            log("async ok=%s height %.3f unreal %.1f,%.1f,%.1f" % (ok, llh.z, pos.x, pos.y, pos.z))
    except Exception as exc:
        log("async_cb_err %s" % exc)
    STATE["done"] = True
    log("DONE")


def tick(dt):
    STATE["ticks"] = STATE.get("ticks", 0) + 1
    if not STATE["done"] and STATE["ticks"] > 2400:
        log("timeout")
        log("DONE")
        STATE["done"] = True


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
veg = None
terrain = None
georef = None
meshes = []
for actor in actors:
    cls = actor.get_class().get_name()
    label = actor.get_actor_label() or ""
    if "CVVegetation" in cls:
        veg = actor
    elif cls == "Cesium3DTileset" and "Terrain" in label:
        terrain = actor
    elif cls == "CesiumGeoreference":
        georef = actor
    elif label.startswith("Shape") and cls == "StaticMeshActor":
        meshes.append(actor)

STATE["georef"] = georef
log("veg %s terrain %s meshes %d" % (bool(veg), bool(terrain), len(meshes)))

picks = []
if meshes:
    ordered = sorted(meshes, key=lambda a: (a.get_actor_location().x, a.get_actor_location().y))
    picks = [ordered[0], ordered[len(ordered)//2], ordered[-1]]

if veg:
    log("sample_ground_dir %s" % hasattr(veg, "sample_ground_at_world"))
    for actor in picks:
        loc = actor.get_actor_location()
        origin, extent = actor.get_actor_bounds(False)
        bottom = origin.z - extent.z
        try:
            result = veg.sample_ground_at_world(loc)
            log("veg_sample %s bottom %.1f result %s" % (actor.get_actor_label(), bottom, result))
        except Exception as exc:
            log("veg_sample %s ERR %s" % (actor.get_actor_label(), exc))
            try:
                result = veg.call_method("sample_ground_at_world", (loc,))
                log("veg_call %s %s" % (actor.get_actor_label(), result))
            except Exception as exc2:
                log("veg_call %s ERR %s" % (actor.get_actor_label(), exc2))

# Async sample
positions = []
for actor in picks:
    loc = actor.get_actor_location()
    llh = georef.transform_unreal_to_longitude_latitude_height(loc)
    positions.append(unreal.Vector(llh.x, llh.y, 0.0))
    log("llh %s %.8f,%.8f,%.3f" % (actor.get_actor_label(), llh.x, llh.y, llh.z))

try:
    cdo = unreal.CesiumSampleHeightMostDetailedAsyncAction.get_default_object()
    action = cdo.call_method("SampleHeightMostDetailed", (terrain, positions))
    STATE["action"] = action
    unreal._ground_sample_state = STATE
    unreal._ground_sample_cb = on_sampled
    unreal._ground_sample_tick = tick
    action.on_heights_sampled.add_callable(unreal._ground_sample_cb)
    action.activate()
    STATE["handle"] = unreal.register_slate_post_tick_callback(unreal._ground_sample_tick)
    log("async_started %s" % action)
except Exception as exc:
    log("async_start ERR %s" % exc)
    log("DONE")
