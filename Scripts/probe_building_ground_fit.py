# -*- coding: utf-8 -*-
"""Measure current building bottoms against landscape, traces, and Cesium ground."""
import math
from collections import Counter

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_building_ground_fit.txt"


def log(msg):
    unreal.log("GROUND_FIT " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def actor_bottom_z(actor):
    origin, extent = actor.get_actor_bounds(False)
    return origin.z - extent.z, origin, extent


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("world %s" % (world.get_path_name() if world else "none"))
log("camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
landscape = None
tilesets = []
georef = None
meshes = []
roots = {}
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
        loc = actor.get_actor_location()
    except Exception:
        continue
    if cls == "Landscape":
        landscape = actor
        log("landscape %s loc %.1f,%.1f,%.1f" % (label, loc.x, loc.y, loc.z))
        try:
            origin, extent = actor.get_actor_bounds(False)
            log("landscape_bounds origin %.1f,%.1f,%.1f extent %.1f,%.1f,%.1f" % (
                origin.x, origin.y, origin.z, extent.x, extent.y, extent.z
            ))
        except Exception as exc:
            log("landscape_bounds %s" % exc)
    elif cls == "Cesium3DTileset":
        tilesets.append(actor)
        url = ""
        ion = ""
        try:
            url = str(actor.get_editor_property("url"))
        except Exception:
            pass
        try:
            ion = str(actor.get_editor_property("ion_asset_id"))
        except Exception:
            pass
        log("tileset %s loc %.1f,%.1f,%.1f url=%s ion=%s" % (label, loc.x, loc.y, loc.z, url, ion))
        members = [name for name in dir(actor) if "height" in name.lower() or "sample" in name.lower() or "terrain" in name.lower()]
        log("tileset_members %s" % ",".join(members[:40]))
    elif cls == "CesiumGeoreference":
        georef = actor
        log("georef %s loc %.1f,%.1f,%.1f" % (label, loc.x, loc.y, loc.z))
        try:
            origin = actor.get_origin_longitude_latitude_height()
            log("georef_llh %.8f,%.8f,%.3f" % (origin.x, origin.y, origin.z))
        except Exception as exc:
            log("georef_llh %s" % exc)
        members = [name for name in dir(actor) if "transform" in name.lower() or "height" in name.lower() or "sample" in name.lower()]
        log("georef_members %s" % ",".join(members[:50]))
    elif label.startswith("Shape") and label.endswith("_Root"):
        roots[label] = actor
    elif label.startswith("Shape") and cls == "StaticMeshActor":
        meshes.append(actor)

log("loaded_shape_mesh %d loaded_shape_root %d tilesets %d landscape %s" % (
    len(meshes), len(roots), len(tilesets), bool(landscape)
))

# Building Z distribution
z_bottom = []
z_loc = []
for actor in meshes:
    loc = actor.get_actor_location()
    bottom, origin, extent = actor_bottom_z(actor)
    z_bottom.append(bottom)
    z_loc.append(loc.z)
if z_bottom:
    log("mesh_loc_z %.1f..%.1f" % (min(z_loc), max(z_loc)))
    log("mesh_bottom_z %.1f..%.1f" % (min(z_bottom), max(z_bottom)))
    buckets = Counter(int(round(z / 100.0) * 100) for z in z_bottom)
    log("bottom_z_100cm_top %s" % buckets.most_common(12))

# Sample buildings across the city
samples = []
if meshes:
    ordered = sorted(meshes, key=lambda a: (a.get_actor_location().x, a.get_actor_location().y))
    picks = [0, len(ordered) // 4, len(ordered) // 2, (3 * len(ordered)) // 4, len(ordered) - 1]
    # also nearest to camera
    nearest = min(meshes, key=lambda a: math.sqrt(
        (a.get_actor_location().x - cam.x) ** 2 + (a.get_actor_location().y - cam.y) ** 2
    ))
    chosen = []
    seen = set()
    for idx in picks:
        actor = ordered[idx]
        if actor.get_name() not in seen:
            chosen.append(actor)
            seen.add(actor.get_name())
    if nearest.get_name() not in seen:
        chosen.append(nearest)
    samples = chosen

# Trace helpers
ignore = list(meshes) + list(roots.values())


def trace_ground(x, y, z_start, z_end):
    start = unreal.Vector(x, y, z_start)
    end = unreal.Vector(x, y, z_end)
    try:
        hit = unreal.SystemLibrary.line_trace_single(
            world,
            start,
            end,
            unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
            True,
            ignore,
            unreal.DrawDebugTrace.NONE,
            True,
        )
    except Exception as exc:
        return "trace_err %s" % exc
    # UE Python line_trace_single returns HitResult or (bool, HitResult)
    hit_result = hit
    blocking = None
    if isinstance(hit, tuple):
        if len(hit) == 2:
            blocking, hit_result = hit
        else:
            hit_result = hit[-1]
    try:
        blocking = bool(hit_result.blocking_hit) if blocking is None else bool(blocking)
    except Exception:
        try:
            blocking = bool(hit_result.get_editor_property("blocking_hit"))
        except Exception:
            blocking = None
    if not blocking:
        return "miss"
    loc = None
    actor_name = ""
    comp_name = ""
    for attr in ("location", "impact_point", "Location"):
        try:
            loc = getattr(hit_result, attr)
            break
        except Exception:
            try:
                loc = hit_result.get_editor_property(attr)
                break
            except Exception:
                pass
    try:
        actor = hit_result.get_actor()
        actor_name = "%s/%s" % (actor.get_class().get_name(), actor.get_actor_label())
    except Exception:
        try:
            actor = hit_result.get_editor_property("hit_actor")
            actor_name = str(actor)
        except Exception:
            pass
    if loc is None:
        return "hit_no_loc actor=%s" % actor_name
    return "hit z=%.1f actor=%s" % (loc.z, actor_name)


def landscape_height(x, y):
    if not landscape:
        return "no_landscape"
    for name in ("get_height_at_location", "get_landscape_height_at_location"):
        fn = getattr(landscape, name, None)
        if callable(fn):
            try:
                return "%s %s" % (name, fn(unreal.Vector(x, y, 0.0)))
            except Exception as exc:
                return "%s ERR %s" % (name, exc)
    return "no_height_api"


# Cesium sample if available
cesium_sample = None
try:
    cesium_sample = unreal.Cesium3DTileset
except Exception:
    cesium_sample = None

for actor in samples:
    loc = actor.get_actor_location()
    bottom, origin, extent = actor_bottom_z(actor)
    log("sample %s loc %.1f,%.1f,%.1f bottom %.1f extent_z %.1f" % (
        actor.get_actor_label(), loc.x, loc.y, loc.z, bottom, extent.z
    ))
    log("  trace_down %s" % trace_ground(loc.x, loc.y, bottom + 50000.0, bottom - 200000.0))
    log("  trace_high %s" % trace_ground(loc.x, loc.y, 200000.0, -200000.0))
    if landscape:
        # try several APIs
        sampled = False
        for name in ("get_height_at_location",):
            fn = getattr(landscape, name, None)
            if callable(fn):
                try:
                    log("  landscape %s" % fn(unreal.Vector(loc.x, loc.y, 0.0)))
                    sampled = True
                except Exception as exc:
                    log("  landscape %s ERR %s" % (name, exc))
        if not sampled:
            log("  landscape_api_missing")

# Landscape collision / component count
if landscape:
    try:
        log("landscape_class %s" % landscape.get_class().get_name())
        comps = landscape.get_components_by_class(unreal.LandscapeHeightfieldCollisionComponent)
        log("landscape_collision_comps %d" % len(comps))
    except Exception as exc:
        log("landscape_collision %s" % exc)

# Cesium for Unreal sample height API
for tileset in tilesets:
    for name in ("sample_height_most_detailed", "SampleHeightMostDetailed"):
        fn = getattr(tileset, name, None)
        log("tileset_api %s %s" % (name, callable(fn)))

# Georeference transforms
if georef:
    for name in (
        "transform_unreal_to_longitude_latitude_height",
        "transform_longitude_latitude_height_to_unreal",
        "inaccurate_transform_unreal_to_longitude_latitude_height",
    ):
        fn = getattr(georef, name, None)
        log("georef_api %s %s" % (name, callable(fn)))
    if samples and hasattr(georef, "transform_unreal_to_longitude_latitude_height"):
        loc = samples[0].get_actor_location()
        try:
            llh = georef.transform_unreal_to_longitude_latitude_height(loc)
            log("sample0_llh %.8f,%.8f,%.3f" % (llh.x, llh.y, llh.z))
        except Exception as exc:
            log("sample0_llh %s" % exc)

log("DONE")
