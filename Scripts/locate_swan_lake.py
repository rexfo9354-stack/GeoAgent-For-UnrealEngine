# -*- coding: utf-8 -*-
"""将 Cesium 原点重新定位到合肥天鹅湖，并飞到该区域。"""
import math
import unreal

# 合肥天鹅湖公园水面中心附近
LON = 117.2416
LAT = 31.8228
HEIGHT_M = 20.0
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\swan_lake_locate_status.txt"


def _write(msg):
    unreal.log("SWAN_LOCATE " + msg)
    try:
        with open(STATUS, "w", encoding="utf-8") as handle:
            handle.write(msg + "\n")
    except Exception:
        pass


editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
georef = unreal.CesiumGeoreference.get_default_georeference(editor_world)
georef.set_editor_property(
    "origin_placement", unreal.OriginPlacement.CARTOGRAPHIC_ORIGIN
)
georef.set_origin_longitude_latitude_height(unreal.Vector(LON, LAT, HEIGHT_M))
try:
    georef.set_actor_label("HefeiSwanLake")
except Exception:
    pass

camera = unreal.Vector(0.0, 80000.0, 55000.0)
toward = unreal.Vector(-camera.x, -camera.y, -camera.z)
horiz = math.hypot(toward.x, toward.y)
yaw = math.degrees(math.atan2(toward.y, toward.x))
pitch = math.degrees(math.atan2(toward.z, horiz))
rotation = unreal.Rotator()
rotation.pitch = pitch
rotation.yaw = yaw
rotation.roll = 0.0
level = unreal.Rotator()
level.pitch = 0.0
level.yaw = 0.0
level.roll = 0.0
georef.set_actor_rotation(level, False)
unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(
    camera, rotation
)

for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    if actor.get_class().get_name() == "PlayerStart":
        actor.set_actor_location(camera, False, True)
        actor.set_actor_rotation(rotation, False)

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    saved = True
except Exception as exc:
    saved = False
    unreal.log_warning("SWAN_LOCATE save failed: %s" % exc)

origin = georef.get_origin_longitude_latitude_height()
_write(
    "READY swan lake lon %.5f lat %.5f height %.1f saved=%s"
    % (origin.x, origin.y, origin.z, saved)
)
