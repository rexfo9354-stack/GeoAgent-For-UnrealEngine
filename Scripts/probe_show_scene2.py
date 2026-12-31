# -*- coding: utf-8 -*-
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_show_scene2_status.txt"


def log(msg):
    unreal.log("PROBE_SHOW " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
log("world %s" % world.get_path_name())
try:
    cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
    log("camera %.1f,%.1f,%.1f rot %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z, rot.pitch, rot.yaw, rot.roll))
except Exception as exc:
    log("camera %s" % exc)

try:
    geo = unreal.CesiumGeoreference.get_default_georeference(world)
    origin = geo.get_origin_longitude_latitude_height()
    log("georef lon=%.6f lat=%.6f h=%.2f" % (origin.x, origin.y, origin.z))
except Exception as exc:
    log("georef %s" % exc)

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
log("loaded %d" % len(actors))
scene = None
lights = 0
skies = 0
for actor in actors:
    cls = actor.get_class().get_name()
    if cls == "DatasmithSceneActor" and (actor.get_actor_label() or "") == "new_scene2":
        scene = actor
    if "Light" in cls:
        lights += 1
    if "Sky" in cls or "Cesium" in cls:
        skies += 1
        try:
            loc = actor.get_actor_location()
            log("env %s %s %.1f,%.1f,%.1f" % (cls, actor.get_actor_label(), loc.x, loc.y, loc.z))
        except Exception:
            log("env %s %s" % (cls, actor.get_actor_label()))
log("lights %d skies_or_cesium %d" % (lights, skies))
if scene:
    loc = scene.get_actor_location()
    log("handle %.1f,%.1f,%.1f hidden=%s" % (loc.x, loc.y, loc.z, scene.is_hidden_ed() if hasattr(scene, "is_hidden_ed") else "?"))
log("DONE")
