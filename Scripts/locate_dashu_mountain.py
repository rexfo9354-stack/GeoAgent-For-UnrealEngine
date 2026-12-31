import math
import unreal

# 合肥大蜀山主峰：北纬 31.84059，东经 117.17079，海拔 284 米
LON = 117.17079
LAT = 31.84059
HEIGHT_M = 284.0

editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
georef = unreal.CesiumGeoreference.get_default_georeference(editor_world)
georef.set_editor_property(
    "origin_placement", unreal.OriginPlacement.CARTOGRAPHIC_ORIGIN
)
# X = 经度，Y = 纬度，Z = 椭球高（米）
georef.set_origin_longitude_latitude_height(unreal.Vector(LON, LAT, HEIGHT_M))
try:
    georef.set_actor_label("DashuMountain")
except Exception:
    pass

# Cesium 局部坐标：+X 东，+Y 南，+Z 上。相机在主峰南侧 600 米、上方 450 米。
camera = unreal.Vector(0.0, 60000.0, 45000.0)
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
unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(camera, rotation)

for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    if actor.get_class().get_name() == "PlayerStart":
        actor.set_actor_location(camera, False, True)
        actor.set_actor_rotation(rotation, False)

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
except Exception as exc:
    unreal.log_warning("保存关卡失败: %s" % exc)

origin = georef.get_origin_longitude_latitude_height()
unreal.log(
    "located Dashu Mountain lon %.5f lat %.5f height %.1f m"
    % (origin.x, origin.y, origin.z)
)
