# -*- coding: utf-8 -*-
"""Move Dashushan artificial model (new_scene + related meshes) to lon/lat."""
import math
import unreal

LABEL = "new_scene"
LON = 117.20
LAT = 31.85
HEIGHT_M = 35.0
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\new_scene_move_llh_status.txt"


def log(msg):
    unreal.log("NEW_SCENE_LLH " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def georef():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    return unreal.CesiumGeoreference.get_default_georeference(world)


def llh_to_ue(georef_actor, lon, lat, height):
    llh = unreal.Vector(float(lon), float(lat), float(height))
    for name in (
        "transform_longitude_latitude_height_position_to_unreal",
        "transform_longitude_latitude_height_to_unreal",
    ):
        fn = getattr(georef_actor, name, None)
        if callable(fn):
            try:
                return fn(llh)
            except TypeError:
                try:
                    return fn(lon, lat, height)
                except Exception:
                    pass
            except Exception as exc:
                log("%s failed: %s" % (name, exc))
    origin = georef_actor.get_origin_longitude_latitude_height()
    return lla_to_esu_cm(lon, lat, height, origin.x, origin.y, origin.z)


def lla_to_esu_cm(lon, lat, height, olon, olat, oheight):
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

    x, y, z = ecef(lon, lat, height)
    ox, oy, oz = ecef(olon, olat, oheight)
    dx, dy, dz = x - ox, y - oy, z - oz
    olon_r, olat_r = math.radians(olon), math.radians(olat)
    osl, ocl = math.sin(olat_r), math.cos(olat_r)
    oso, oco = math.sin(olon_r), math.cos(olon_r)
    east = -oso * dx + oco * dy
    north = -osl * oco * dx - osl * oso * dy + ocl * dz
    up = ocl * oco * dx + ocl * oso * dy + osl * dz
    return unreal.Vector(east * 100.0, -north * 100.0, up * 100.0)


def find_scene():
    exact, fuzzy = [], []
    for actor in actors_sub().get_all_level_actors():
        try:
            label = actor.get_actor_label() or ""
        except Exception:
            continue
        cls = actor.get_class().get_name()
        if cls != "DatasmithSceneActor":
            continue
        if label == LABEL:
            exact.append(actor)
        elif LABEL.lower() in label.lower():
            fuzzy.append(actor)
    return exact[0] if exact else (fuzzy[0] if fuzzy else None)


def related_actors(scene):
    out = []
    for prop in ("related_actors", "RelatedActors"):
        try:
            value = scene.get_editor_property(prop)
        except Exception:
            continue
        if not value:
            continue
        try:
            items = value.values()
        except Exception:
            items = list(value) if value else []
        for actor in items:
            if actor:
                out.append(actor)
        if out:
            break
    return out


def mesh_path(actor):
    try:
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
    except Exception:
        return ""
    if not comp or not comp.static_mesh:
        return ""
    try:
        return comp.static_mesh.get_path_name()
    except Exception:
        return ""


def collect_model_actors(scene):
    related = related_actors(scene)
    related_ids = set(id(a) for a in related)
    extras = []
    for actor in actors_sub().get_all_level_actors():
        if actor == scene or id(actor) in related_ids:
            continue
        cls = actor.get_class().get_name()
        path = mesh_path(actor).replace("\\", "/")
        label = ""
        try:
            label = actor.get_actor_label() or ""
        except Exception:
            pass
        if "/new_scene/" in path or label.startswith("new_scene") or "HefeiCity" in label:
            extras.append(actor)
        elif cls == "StaticMeshActor" and label and ("new_scene" in label.lower() or label.startswith("Mesh_")):
            # only include meshes near the current scene handle (within 20 km)
            try:
                d = (actor.get_actor_location() - scene.get_actor_location()).size()
            except Exception:
                d = 1e18
            if d < 2000000.0:
                extras.append(actor)
    return related + extras


def attach_globe_anchor(actor, lon, lat, height):
    comp_cls = getattr(unreal, "CesiumGlobeAnchorComponent", None)
    if comp_cls is None:
        return False
    comp = actor.get_component_by_class(comp_cls)
    if comp is None:
        for adder in ("add_component_by_class", "add_actor_component"):
            fn = getattr(actor, adder, None)
            if not callable(fn):
                continue
            try:
                if adder == "add_component_by_class":
                    comp = fn(comp_cls, False, unreal.Transform(), False)
                else:
                    comp = fn(comp_cls, "CesiumGlobeAnchor", False)
                break
            except Exception:
                pass
    if comp is None:
        return False
    fn = getattr(comp, "move_to_longitude_latitude_height", None)
    if callable(fn):
        try:
            fn(unreal.Vector(float(lon), float(lat), float(height)))
            return True
        except Exception as exc:
            log("anchor move failed: %s" % exc)
    return False


open(STATUS, "w", encoding="utf-8").write("")
scene = find_scene()
if scene is None:
    log("FAIL no new_scene DatasmithSceneActor")
    raise RuntimeError("missing new_scene")

geo = georef()
origin = geo.get_origin_longitude_latitude_height()
log(
    "origin lon=%.5f lat=%.5f h=%.1f target=%.5f,%.5f,%.1f"
    % (origin.x, origin.y, origin.z, LON, LAT, HEIGHT_M)
)

before = scene.get_actor_location()
models = collect_model_actors(scene)
log("related/model actors %d" % len(models))

target = llh_to_ue(geo, LON, LAT, HEIGHT_M)
delta = unreal.Vector(target.x - before.x, target.y - before.y, target.z - before.z)
log(
    "before=%.1f,%.1f,%.1f target=%.1f,%.1f,%.1f delta=%.1f,%.1f,%.1f"
    % (before.x, before.y, before.z, target.x, target.y, target.z, delta.x, delta.y, delta.z)
)

# Move related meshes by the same world delta first, then place handle.
moved = 0
for actor in models:
    try:
        loc = actor.get_actor_location()
        actor.set_actor_location(
            unreal.Vector(loc.x + delta.x, loc.y + delta.y, loc.z + delta.z),
            False,
            True,
        )
        moved += 1
    except Exception as exc:
        log("move fail %s: %s" % (actor.get_actor_label(), exc))

used_anchor = attach_globe_anchor(scene, LON, LAT, HEIGHT_M)
if not used_anchor:
    scene.set_actor_location(target, False, True)
    scene.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
after = scene.get_actor_location()

try:
    scene.set_folder_path("HefeiCity")
except Exception:
    pass

# Frame camera
cam = unreal.Vector(after.x, after.y - 80000.0, after.z + 60000.0)
look = unreal.MathLibrary.find_look_at_rotation(cam, after)
try:
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, look)
except Exception as exc:
    log("camera %s" % exc)

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    saved = True
except Exception as exc:
    saved = False
    log("save %s" % exc)

log(
    "READY moved=%d anchor=%s after=%.1f,%.1f,%.1f llh=%.5f,%.5f,%.1f saved=%s"
    % (moved, used_anchor, after.x, after.y, after.z, LON, LAT, HEIGHT_M, saved)
)
