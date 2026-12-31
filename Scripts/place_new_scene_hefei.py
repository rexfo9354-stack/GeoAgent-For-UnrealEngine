# -*- coding: utf-8 -*-
"""Place DatasmithSceneActor 'new_scene' at Hefei Cesium coordinates."""
import math
import unreal

LABEL = "new_scene"
# Project Cesium / Hefei home (Dashu Mountain georef).
LON = 117.17079
LAT = 31.84059
# City-ground ellipsoid height near Hefei plains (m). Origin itself is 284 m peak.
HEIGHT_M = 35.0
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\new_scene_place_status.txt"


def _log(msg):
    unreal.log("NEW_SCENE_PLACE " + msg)


def _warn(msg):
    unreal.log_warning("NEW_SCENE_PLACE " + msg)


def _write(msg):
    try:
        with open(STATUS, "w", encoding="utf-8") as f:
            f.write(msg + "\n")
    except Exception:
        pass
    _log(msg)


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _find_new_scene():
    hits = []
    for actor in _actors().get_all_level_actors():
        label = ""
        try:
            label = actor.get_actor_label()
        except Exception:
            pass
        cls = actor.get_class().get_name()
        if label == LABEL or (LABEL.lower() in label.lower() and "Datasmith" in cls):
            hits.append(actor)
        elif cls == "DatasmithSceneActor" and LABEL.lower() in label.lower():
            hits.append(actor)
    # Prefer exact label match.
    exact = [a for a in hits if a.get_actor_label() == LABEL]
    return exact[0] if exact else (hits[0] if hits else None)


def _spawn_from_asset():
    paths = [
        "/Game/hefeiCity/new_scene/new_scene",
        "/Game/hefeiCity/new_scene",
    ]
    for path in paths:
        asset = unreal.EditorAssetLibrary.load_asset(path)
        if asset is None:
            continue
        _log("loaded asset %s type %s" % (path, asset.get_class().get_name()))
        # DatasmithScene asset: spawn DatasmithSceneActor
        try:
            actor = _actors().spawn_actor_from_object(asset, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
            if actor:
                actor.set_actor_label(LABEL)
                return actor
        except Exception as exc:
            _warn("spawn_from_object failed: %s" % exc)
        try:
            cls = unreal.DatasmithSceneActor
            actor = _actors().spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
            if actor:
                actor.set_actor_label(LABEL)
                # Try assign scene
                for prop in ("scene", "datasmith_scene", "DatasmithScene"):
                    try:
                        actor.set_editor_property(prop, asset)
                        break
                    except Exception:
                        pass
                return actor
        except Exception as exc:
            _warn("spawn DatasmithSceneActor failed: %s" % exc)
    return None


def _georef():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    return unreal.CesiumGeoreference.get_default_georeference(world)


def _llh_to_ue(georef, lon, lat, height):
    llh = unreal.Vector(float(lon), float(lat), float(height))
    # Prefer native Cesium API when available.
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
    # Fallback ESU relative to current origin (cm).
    origin = georef.get_origin_longitude_latitude_height()
    return _lla_to_esu_cm(lon, lat, height, origin.x, origin.y, origin.z)


def _lla_to_esu_cm(lon, lat, height, olon, olat, oheight):
    a = 6378137.0
    f = 1.0 / 298.257223563
    e2 = f * (2.0 - f)

    def ecef(lo, la, h):
        lo_r = math.radians(lo)
        la_r = math.radians(la)
        sl, cl = math.sin(la_r), math.cos(la_r)
        so, co = math.sin(lo_r), math.cos(lo_r)
        n = a / math.sqrt(1.0 - e2 * sl * sl)
        x = (n + h) * cl * co
        y = (n + h) * cl * so
        z = (n * (1.0 - e2) + h) * sl
        return x, y, z

    x, y, z = ecef(lon, lat, height)
    ox, oy, oz = ecef(olon, olat, oheight)
    dx, dy, dz = x - ox, y - oy, z - oz
    olon_r = math.radians(olon)
    olat_r = math.radians(olat)
    osl, ocl = math.sin(olat_r), math.cos(olat_r)
    oso, oco = math.sin(olon_r), math.cos(olon_r)
    east = -oso * dx + oco * dy
    north = -osl * oco * dx - osl * oso * dy + ocl * dz
    up = ocl * oco * dx + ocl * oso * dy + osl * dz
    return unreal.Vector(east * 100.0, -north * 100.0, up * 100.0)


def _attach_globe_anchor(actor, lon, lat, height):
    comp_cls = getattr(unreal, "CesiumGlobeAnchorComponent", None)
    if comp_cls is None:
        return False
    comp = actor.get_component_by_class(comp_cls)
    if comp is None:
        try:
            comp = actor.add_component_by_class(comp_cls, False, unreal.Transform(), False)
        except Exception:
            try:
                comp = actor.add_actor_component(comp_cls, "CesiumGlobeAnchor", False)
            except Exception as exc:
                _warn("add globe anchor failed: %s" % exc)
                return False
    if comp is None:
        return False
    llh = unreal.Vector(float(lon), float(lat), float(height))
    fn = getattr(comp, "move_to_longitude_latitude_height", None)
    if callable(fn):
        try:
            fn(llh)
            return True
        except Exception as exc:
            _warn("anchor move failed: %s" % exc)
    return False


def _frame(loc):
    cam = unreal.Vector(loc.x, loc.y - 80000.0, loc.z + 60000.0)
    target = unreal.Vector(loc.x, loc.y, loc.z)
    rot = unreal.MathLibrary.find_look_at_rotation(cam, target)
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, rot)


def setup():
    actor = _find_new_scene()
    if actor is None:
        _log("actor not in level, trying spawn from asset")
        actor = _spawn_from_asset()
    if actor is None:
        # List candidates for diagnosis
        names = []
        for a in _actors().get_all_level_actors():
            cls = a.get_class().get_name()
            if "Datasmith" in cls or "new_scene" in a.get_actor_label().lower():
                names.append("%s:%s" % (cls, a.get_actor_label()))
        _write("FAIL no new_scene actor; candidates=%s" % (names[:40],))
        return

    georef = _georef()
    origin = georef.get_origin_longitude_latitude_height()
    _log(
        "found %s class=%s origin lon=%.5f lat=%.5f h=%.1f"
        % (actor.get_actor_label(), actor.get_class().get_name(), origin.x, origin.y, origin.z)
    )

    before = actor.get_actor_location()
    used_anchor = _attach_globe_anchor(actor, LON, LAT, HEIGHT_M)
    if not used_anchor:
        loc = _llh_to_ue(georef, LON, LAT, HEIGHT_M)
        actor.set_actor_location(loc, False, True)
        # Keep upright in ESU: identity rotation matches East-South-Up local frame.
        actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
    else:
        loc = actor.get_actor_location()

    try:
        actor.set_folder_path("HefeiCity")
    except Exception:
        pass

    _frame(loc)
    try:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    except Exception:
        try:
            unreal.EditorLevelLibrary.save_current_level()
        except Exception as exc:
            _warn("save failed: %s" % exc)

    after = actor.get_actor_location()
    _write(
        "READY label=%s class=%s anchor=%s before=%.1f,%.1f,%.1f after=%.1f,%.1f,%.1f llh=%.5f,%.5f,%.1f"
        % (
            actor.get_actor_label(),
            actor.get_class().get_name(),
            used_anchor,
            before.x,
            before.y,
            before.z,
            after.x,
            after.y,
            after.z,
            LON,
            LAT,
            HEIGHT_M,
        )
    )


setup()


