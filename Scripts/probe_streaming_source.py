# -*- coding: utf-8 -*-
"""Find editor streaming anchors versus city building cells."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_streaming_source.txt"


def log(msg):
    unreal.log("STREAM_SRC " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("viewport_camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
for actor in actors:
    try:
        cls = actor.get_class().get_name()
        label = actor.get_actor_label() or ""
    except Exception:
        continue
    if cls in ("PlayerStart", "CesiumGeoreference", "WorldPartitionMiniMap", "DefaultPhysicsVolume", "WorldSettings") or "Georeference" in cls:
        loc = actor.get_actor_location()
        log("anchor %s %s %.1f,%.1f,%.1f" % (cls, label, loc.x, loc.y, loc.z))
        if cls == "CesiumGeoreference":
            try:
                origin = actor.get_origin_longitude_latitude_height()
                log("georef_origin %.6f,%.6f,%.2f" % (origin.x, origin.y, origin.z))
            except Exception as exc:
                log("georef_origin %s" % exc)

# Player controller / view target if any
try:
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    log("player_controller %s" % pc)
except Exception as exc:
    log("player_controller %s" % exc)

try:
    edm = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    log("editor_world %s" % edm.get_editor_world().get_path_name())
except Exception as exc:
    log("editor_world %s" % exc)

log("DONE")
