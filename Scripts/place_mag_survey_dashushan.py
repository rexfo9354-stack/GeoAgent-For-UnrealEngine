# -*- coding: utf-8 -*-
"""
在 GameMap 中放置「大蜀山地磁采集作业区」Cesium3DTileset，并飞到作业区中心。

用法（编辑器 Python 控制台 / -ExecutePythonScript）：
  py "D:/UrealEngie/gameBaseFatapro/Scripts/place_mag_survey_dashushan.py"
"""
import math
import os
import unreal

LABEL = "MagSurvey_Dashushan"
TILESET_FILE = r"D:/UrealEngie/gameBaseFatapro/Content/CesiumData/mag_survey_dashushan/tileset.json"
TILESET_URL = "file:///" + TILESET_FILE.replace("\\", "/")
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\mag_survey_dashushan_place_status.txt"

# 作业区中心（与 build_dashushan_mag_survey.py 一致）
CENTER_LON = 117.19
CENTER_LAT = 31.855
HEIGHT_M = 45.0


def _log(msg):
    unreal.log("MAG_SURVEY " + msg)


def _warn(msg):
    unreal.log_warning("MAG_SURVEY " + msg)


def _write(msg):
    try:
        os.makedirs(os.path.dirname(STATUS), exist_ok=True)
        with open(STATUS, "w", encoding="utf-8") as f:
            f.write(msg + "\n")
    except Exception:
        pass
    _log(msg)


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _georef():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    return unreal.CesiumGeoreference.get_default_georeference(world)


def _find_existing():
    hits = []
    for actor in _actors().get_all_level_actors():
        try:
            label = actor.get_actor_label()
        except Exception:
            label = ""
        cls = actor.get_class().get_name()
        if label == LABEL or (cls == "Cesium3DTileset" and "MagSurvey" in label):
            hits.append(actor)
    return hits[0] if hits else None


def _set_tileset_url(actor, url):
    for prop in ("url", "Url", "source_url", "tileset_url"):
        try:
            actor.set_editor_property(prop, url)
            return prop
        except Exception:
            pass
    # Cesium 2.16: often Source=FromUrl + Url
    try:
        actor.set_editor_property("source", unreal.CesiumDataSource.FROM_URL)
    except Exception:
        try:
            # enum by int fallback
            actor.set_editor_property("source", 1)
        except Exception as exc:
            _warn("set source failed: %s" % exc)
    try:
        actor.set_editor_property("url", url)
        return "url"
    except Exception as exc:
        _warn("set url failed: %s" % exc)
        return None


def _spawn_tileset():
    if not os.path.isfile(TILESET_FILE):
        _write("FAIL missing tileset: %s" % TILESET_FILE)
        return None
    existing = _find_existing()
    if existing:
        _set_tileset_url(existing, TILESET_URL)
        existing.set_actor_label(LABEL)
        _write("updated existing %s url=%s" % (LABEL, TILESET_URL))
        return existing
    cls = getattr(unreal, "Cesium3DTileset", None)
    if cls is None:
        _write("FAIL Cesium3DTileset class not found")
        return None
    actor = _actors().spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    if not actor:
        _write("FAIL spawn Cesium3DTileset")
        return None
    actor.set_actor_label(LABEL)
    prop = _set_tileset_url(actor, TILESET_URL)
    _write("spawned %s prop=%s url=%s" % (LABEL, prop, TILESET_URL))
    return actor


def _llh_to_ue(georef, lon, lat, height):
    llh = unreal.Vector(float(lon), float(lat), float(height))
    for name in (
        "transform_longitude_latitude_height_position_to_unreal",
        "transform_longitude_latitude_height_to_unreal",
    ):
        fn = getattr(georef, name, None)
        if callable(fn):
            try:
                return fn(llh)
            except TypeError:
                try:
                    return fn(lon, lat, height)
                except Exception:
                    pass
            except Exception as exc:
                _warn("%s failed: %s" % (name, exc))
    origin = georef.get_origin_longitude_latitude_height()
    return _lla_to_esu_cm(lon, lat, height, origin.x, origin.y, origin.z)


def _lla_to_esu_cm(lon, lat, height, olon, olat, oheight):
    a = 6378137.0
    f = 1.0 / 298.257223563
    e2 = f * (2.0 - f)

    def ecef(lo, la, h):
        lo_r, la_r = math.radians(lo), math.radians(la)
        s, c = math.sin(la_r), math.cos(la_r)
        n = a / math.sqrt(1.0 - e2 * s * s)
        return (
            (n + h) * c * math.cos(lo_r),
            (n + h) * c * math.sin(lo_r),
            (n * (1.0 - e2) + h) * s,
        )

    p = ecef(lon, lat, height)
    o = ecef(olon, olat, oheight)
    lo_r, la_r = math.radians(olon), math.radians(olat)
    slo, clo, sla, cla = math.sin(lo_r), math.cos(lo_r), math.sin(la_r), math.cos(la_r)
    east = (-slo, clo, 0.0)
    # Cesium UE local: East-South-Up → Y is south = -north
    north = (-sla * clo, -sla * slo, cla)
    up = (cla * clo, cla * slo, sla)
    dx, dy, dz = p[0] - o[0], p[1] - o[1], p[2] - o[2]
    e = dx * east[0] + dy * east[1] + dz * east[2]
    n = dx * north[0] + dy * north[1] + dz * north[2]
    u = dx * up[0] + dy * up[1] + dz * up[2]
    return unreal.Vector(e * 100.0, (-n) * 100.0, u * 100.0)


def _fly_camera(georef):
    # 相机放在作业区南侧上空俯视
    cam_llh_lon, cam_llh_lat = CENTER_LON, CENTER_LAT - 0.004
    cam_h = HEIGHT_M + 900.0
    loc = _llh_to_ue(georef, cam_llh_lon, cam_llh_lat, cam_h)
    target = _llh_to_ue(georef, CENTER_LON, CENTER_LAT, HEIGHT_M + 50.0)
    toward = unreal.Vector(target.x - loc.x, target.y - loc.y, target.z - loc.z)
    horiz = math.hypot(toward.x, toward.y)
    yaw = math.degrees(math.atan2(toward.y, toward.x))
    pitch = math.degrees(math.atan2(toward.z, horiz))
    rot = unreal.Rotator()
    rot.pitch = pitch
    rot.yaw = yaw
    rot.roll = 0.0
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(loc, rot)
    _log("camera -> lon %.5f lat %.5f h %.1f" % (cam_llh_lon, cam_llh_lat, cam_h))


def main():
    if not os.path.isfile(TILESET_FILE):
        _write("FAIL tileset missing, run Tools/MagSurvey/build_dashushan_mag_survey.py first")
        return
    georef = _georef()
    if georef is None:
        _write("FAIL no CesiumGeoreference")
        return
    actor = _spawn_tileset()
    if actor is None:
        return
    _fly_camera(georef)
    try:
        unreal.EditorLoadingAndSavingUtils.save_current_level()
    except Exception as exc:
        _warn("save level failed: %s" % exc)
    _write("OK placed %s at center %.5f,%.5f" % (LABEL, CENTER_LON, CENTER_LAT))


main()
