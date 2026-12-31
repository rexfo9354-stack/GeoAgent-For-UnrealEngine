# -*- coding: utf-8 -*-
"""Sample Cesium World Terrain heights under a few city buildings."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_cesium_sample_heights.txt"
STATE = {"done": False, "action": None, "handle": None, "ticks": 0}


def log(msg):
    unreal.log("CESIUM_SAMPLE " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def on_sampled(result, warnings):
    try:
        log("callback count %d warnings %d" % (len(result), len(warnings)))
        for warning in list(warnings)[:8]:
            log("warning %s" % warning)
        georef = STATE.get("georef")
        for item in result:
            llh = item.longitude_latitude_height
            ok = bool(item.sample_success)
            unreal_pos = None
            if georef:
                try:
                    unreal_pos = georef.transform_longitude_latitude_height_to_unreal(llh)
                except Exception as exc:
                    log("convert_err %s" % exc)
            if unreal_pos:
                log("result ok=%s llh %.8f,%.8f,%.3f unreal %.1f,%.1f,%.1f" % (
                    ok, llh.x, llh.y, llh.z, unreal_pos.x, unreal_pos.y, unreal_pos.z
                ))
            else:
                log("result ok=%s llh %.8f,%.8f,%.3f" % (ok, llh.x, llh.y, llh.z))
    except Exception as exc:
        log("callback_err %s" % exc)
    STATE["done"] = True
    log("DONE")


def tick(dt):
    STATE["ticks"] += 1
    if STATE["done"] and STATE["handle"] is not None:
        try:
            unreal.unregister_slate_post_tick_callback(STATE["handle"])
        except Exception:
            pass
        STATE["handle"] = None
    elif STATE["ticks"] > 1800 and not STATE["done"]:
        log("timeout ticks %d" % STATE["ticks"])
        log("DONE")
        STATE["done"] = True


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
terrain = None
georef = None
meshes = []
for actor in actors:
    cls = actor.get_class().get_name()
    label = actor.get_actor_label() or ""
    if cls == "Cesium3DTileset" and "Terrain" in label:
        terrain = actor
    elif cls == "CesiumGeoreference":
        georef = actor
    elif label.startswith("Shape") and cls == "StaticMeshActor":
        meshes.append(actor)

STATE["georef"] = georef
log("terrain %s georef %s meshes %d" % (bool(terrain), bool(georef), len(meshes)))
if not terrain or not georef or not meshes:
    log("DONE")
    raise SystemExit(0)

ordered = sorted(meshes, key=lambda a: (a.get_actor_location().x, a.get_actor_location().y))
picks = [ordered[0], ordered[len(ordered)//4], ordered[len(ordered)//2], ordered[(3*len(ordered))//4], ordered[-1]]
positions = []
for actor in picks:
    loc = actor.get_actor_location()
    origin, extent = actor.get_actor_bounds(False)
    bottom = origin.z - extent.z
    llh = georef.transform_unreal_to_longitude_latitude_height(loc)
    log("input %s loc %.1f,%.1f,%.1f bottom %.1f llh %.8f,%.8f,%.3f" % (
        actor.get_actor_label(), loc.x, loc.y, loc.z, bottom, llh.x, llh.y, llh.z
    ))
    positions.append(unreal.Vector(llh.x, llh.y, llh.z))

action = unreal.CesiumSampleHeightMostDetailedAsyncAction.sample_height_most_detailed(terrain, positions)
STATE["action"] = action
# Keep Python callbacks alive after this script returns.
unreal._cesium_sample_state = STATE
unreal._cesium_sample_on_sampled = on_sampled
unreal._cesium_sample_tick = tick
action.on_heights_sampled.add_callable(unreal._cesium_sample_on_sampled)
action.activate()
STATE["handle"] = unreal.register_slate_post_tick_callback(unreal._cesium_sample_tick)
log("sampling_started %d" % len(positions))
