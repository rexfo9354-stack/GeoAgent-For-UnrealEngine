# -*- coding: utf-8 -*-
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\brighten_scene2_view_status.txt"


def log(msg):
    unreal.log("BRIGHT_VIEW " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()

for actor in actors:
    cls = actor.get_class().get_name()
    label = ""
    try:
        label = actor.get_actor_label() or ""
    except Exception:
        pass
    if "Ultra_Dynamic" in cls or "Sky" in cls or "Light" in cls or "Fog" in cls or "Cesium3DTileset" in cls:
        hidden = "?"
        try:
            hidden = actor.is_hidden_ed()
        except Exception:
            pass
        log("actor %s %s hidden=%s" % (cls, label, hidden))
        if "Ultra_Dynamic_Sky" in cls:
            for prop in (
                "time_of_day",
                "Time_of_Day",
                "time of day",
                "cloud_coverage",
                "fog",
            ):
                try:
                    log("uds %s=%s" % (prop, actor.get_editor_property(prop)))
                except Exception:
                    pass
            try:
                names = [str(n) for n in actor.get_editor_property_names()]
                interesting = [n for n in names if "time" in n.lower() or "fog" in n.lower() or "cloud" in n.lower() or "night" in n.lower()]
                log("uds_props %s" % ", ".join(interesting[:30]))
            except Exception as exc:
                log("uds_props %s" % exc)

cmds = [
    "viewmode lit",
    "r.ScreenPercentage 100",
    "ShowFlag.Atmosphere 1",
    "ShowFlag.Lighting 1",
    "ShowFlag.StaticMeshes 1",
    "ShowFlag.Grid 1",
    "r.Fog 0",
    "ShowFlag.Fog 0",
    "ShowFlag.VolumetricFog 0",
]
for cmd in cmds:
    try:
        unreal.SystemLibrary.execute_console_command(world, cmd)
        log("cmd %s" % cmd)
    except Exception as exc:
        log("cmd %s %s" % (cmd, exc))

# Daytime if UDS exposes time of day.
for actor in actors:
    if "Ultra_Dynamic_Sky" not in actor.get_class().get_name():
        continue
    for prop, value in (("Time of Day", 1200.0), ("time_of_day", 1200.0), ("Time_of_Day", 1200.0)):
        try:
            actor.set_editor_property(prop, value)
            log("set %s %s" % (prop, value))
            break
        except Exception:
            continue

look = unreal.Vector(120000.0, -120000.0, -22000.0)
cam = unreal.Vector(120000.0, -180000.0, 55000.0)
rot = unreal.MathLibrary.find_look_at_rotation(cam, look)
unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, rot)
log("camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))

try:
    unreal.EditorLevelLibrary.editor_invalidate_viewports()
    log("invalidate")
except Exception as exc:
    log("invalidate %s" % exc)

try:
    unreal.SystemLibrary.execute_console_command(world, "HighResShot 1280x1280")
    log("highresshot")
except Exception as exc:
    log("highresshot %s" % exc)

log("DONE")
