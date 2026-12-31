# -*- coding: utf-8 -*-
"""Move new_scene2 (and new_scene) artificial buildings to lon/lat as one cluster."""
import math
import unreal

TARGETS = (
    ("new_scene2", "/new_scene2/", "/hefei_building/"),
    ("new_scene", "/new_scene/", None),
)
LON = 117.20
LAT = 31.85
HEIGHT_M = 35.0
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\move_manual_buildings_status.txt"


def log(msg):
    unreal.log("MOVE_MANUAL " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def georef():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    return unreal.CesiumGeoreference.get_default_georeference(world)


def llh_to_ue(geo, lon, lat, height):
    origin = geo.get_origin_longitude_latitude_height()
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
    ox, oy, oz = ecef(origin.x, origin.y, origin.z)
    dx, dy, dz = x - ox, y - oy, z - oz
    olon_r, olat_r = math.radians(origin.x), math.radians(origin.y)
    osl, ocl = math.sin(olat_r), math.cos(olat_r)
    oso, oco = math.sin(olon_r), math.cos(olon_r)
    east = -oso * dx + oco * dy
    north = -osl * oco * dx - osl * oso * dy + ocl * dz
    up = ocl * oco * dx + ocl * oso * dy + osl * dz
    # Prefer Cesium API
    for name in (
        "transform_longitude_latitude_height_position_to_unreal",
        "transform_longitude_latitude_height_to_unreal",
    ):
        fn = getattr(geo, name, None)
        if callable(fn):
            try:
                return fn(unreal.Vector(float(lon), float(lat), float(height)))
            except TypeError:
                try:
                    return fn(lon, lat, height)
                except Exception:
                    pass
            except Exception:
                pass
    return unreal.Vector(east * 100.0, -north * 100.0, up * 100.0)


def find_scene(label):
    for actor in actors_sub().get_all_level_actors():
        try:
            if actor.get_class().get_name() != "DatasmithSceneActor":
                continue
            if (actor.get_actor_label() or "") == label:
                return actor
        except Exception:
            continue
    return None


def related(scene):
    for prop in ("related_actors", "RelatedActors"):
        try:
            value = scene.get_editor_property(prop)
        except Exception:
            continue
        if not value:
            continue
        try:
            items = list(value.values())
        except Exception:
            items = []
        out = []
        seen = set()
        for actor in items:
            if not actor or actor == scene:
                continue
            key = id(actor)
            if key in seen:
                continue
            seen.add(key)
            out.append(actor)
        if out:
            return out
    return []


def mesh_path(actor):
    try:
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
        if comp and comp.static_mesh:
            return comp.static_mesh.get_path_name().replace("\\", "/")
    except Exception:
        pass
    return ""


def collect_by_path(markers):
    out = []
    markers = [m for m in markers if m]
    for actor in actors_sub().get_all_level_actors():
        path = mesh_path(actor)
        label = ""
        try:
            label = actor.get_actor_label() or ""
        except Exception:
            pass
        hit = False
        for marker in markers:
            if marker and (marker in path or marker.strip("/") in label.lower()):
                hit = True
                break
        if hit:
            out.append(actor)
    return out


def roots_only(actors):
    ids = set(id(a) for a in actors)
    roots = []
    children = 0
    for actor in actors:
        try:
            parent = actor.get_attach_parent_actor()
        except Exception:
            parent = None
        if parent is not None and id(parent) in ids:
            children += 1
            continue
        roots.append(actor)
    return roots, children


def cluster_center(actors):
    sx = sy = sz = 0.0
    n = 0
    for actor in actors:
        try:
            loc = actor.get_actor_location()
        except Exception:
            continue
        sx += loc.x
        sy += loc.y
        sz += loc.z
        n += 1
    if n <= 0:
        return None, 0
    return unreal.Vector(sx / n, sy / n, sz / n), n


def move_actors(actors, delta):
    moved = 0
    failed = 0
    for actor in actors:
        try:
            loc = actor.get_actor_location()
            actor.set_actor_location(
                unreal.Vector(loc.x + delta.x, loc.y + delta.y, loc.z + delta.z),
                False,
                True,
            )
            moved += 1
        except Exception:
            failed += 1
    return moved, failed


open(STATUS, "w", encoding="utf-8").write("")
geo = georef()
origin = geo.get_origin_longitude_latitude_height()
target = llh_to_ue(geo, LON, LAT, HEIGHT_M)
log(
    "origin=%.5f,%.5f,%.1f target_llh=%.5f,%.5f,%.1f target_ue=%.1f,%.1f,%.1f"
    % (origin.x, origin.y, origin.z, LON, LAT, HEIGHT_M, target.x, target.y, target.z)
)

any_ok = False
for label, path_a, path_b in TARGETS:
    scene = find_scene(label)
    if scene is None:
        log("skip missing %s" % label)
        continue
    rel = related(scene)
    extras = collect_by_path([path_a, path_b, label.lower()])
    # merge unique
    seen = set()
    models = []
    for actor in rel + extras:
        key = id(actor)
        if key in seen or actor == scene:
            continue
        seen.add(key)
        models.append(actor)
    roots, child_n = roots_only(models)
    center, n = cluster_center(roots if roots else models)
    handle_before = scene.get_actor_location()
    log(
        "%s handle=%.1f,%.1f,%.1f related=%d extras=%d models=%d roots=%d children=%d center_n=%d"
        % (
            label,
            handle_before.x,
            handle_before.y,
            handle_before.z,
            len(rel),
            len(extras),
            len(models),
            len(roots),
            child_n,
            n,
        )
    )
    if center is None:
        # no meshes: just move handle
        scene.set_actor_location(target, False, True)
        log("%s ONLY_HANDLE moved to target" % label)
        any_ok = True
        continue

    log(
        "%s center=%.1f,%.1f,%.1f"
        % (label, center.x, center.y, center.z)
    )
    delta = unreal.Vector(target.x - center.x, target.y - center.y, target.z - center.z)
    log("%s delta=%.1f,%.1f,%.1f" % (label, delta.x, delta.y, delta.z))

    moved, failed = move_actors(roots if roots else models, delta)
    scene.set_actor_location(target, False, True)
    scene.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
    try:
        scene.set_folder_path("HefeiCity")
    except Exception:
        pass
    after = scene.get_actor_location()
    sample = None
    if roots:
        sample = roots[0].get_actor_location()
    log(
        "%s READY moved=%d failed=%d handle_after=%.1f,%.1f,%.1f sample=%s"
        % (
            label,
            moved,
            failed,
            after.x,
            after.y,
            after.z,
            ("%.1f,%.1f,%.1f" % (sample.x, sample.y, sample.z)) if sample else "none",
        )
    )
    any_ok = True

if not any_ok:
    log("FAIL no datasmith scenes found")
    raise RuntimeError("no scenes")

cam = unreal.Vector(target.x, target.y - 120000.0, target.z + 90000.0)
look = unreal.MathLibrary.find_look_at_rotation(cam, target)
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
log("DONE saved=%s" % saved)
