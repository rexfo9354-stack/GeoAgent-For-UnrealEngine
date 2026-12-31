# -*- coding: utf-8 -*-
"""Probe artificial building clusters around old Dashushan vs target LLH."""
import math
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_manual_models_status.txt"


def log(msg):
    unreal.log("PROBE_MANUAL " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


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
    return unreal.Vector(east * 100.0, -north * 100.0, up * 100.0)


open(STATUS, "w", encoding="utf-8").write("")
geo = georef()
origin = geo.get_origin_longitude_latitude_height()
log("origin %.5f %.5f %.1f" % (origin.x, origin.y, origin.z))

points = {
    "old_dashu": llh_to_ue(geo, 117.17079, 31.84059, 35.0),
    "target": llh_to_ue(geo, 117.20, 31.85, 35.0),
    "swan": llh_to_ue(geo, 117.2416, 31.8228, 20.0),
}
for key, loc in points.items():
    log("point %s = %.1f %.1f %.1f" % (key, loc.x, loc.y, loc.z))

# Classify interesting actors
buckets = {
    "new_scene": [],
    "datasmith": [],
    "shushan": [],
    "hefei": [],
    "pcg": [],
    "white": [],
    "hall": [],
    "static_near_old": [],
    "static_near_target": [],
}
old = points["old_dashu"]
target = points["target"]
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
count = 0
for actor in sub.get_all_level_actors():
    count += 1
    try:
        label = actor.get_actor_label() or ""
    except Exception:
        label = ""
    cls = actor.get_class().get_name()
    try:
        loc = actor.get_actor_location()
    except Exception:
        continue
    low = label.lower()
    path = ""
    try:
        if cls == "StaticMeshActor":
            comp = actor.get_component_by_class(unreal.StaticMeshComponent)
            if comp and comp.static_mesh:
                path = comp.static_mesh.get_path_name()
    except Exception:
        pass
    info = "%s|%s|%.0f,%.0f,%.0f|%s" % (cls, label, loc.x, loc.y, loc.z, path[-80:])

    if "new_scene" in low or "/new_scene/" in path.replace("\\", "/"):
        buckets["new_scene"].append(info)
    if "Datasmith" in cls:
        buckets["datasmith"].append(info)
    if "shushan" in low or "dashu" in low:
        buckets["shushan"].append(info)
    if "hefei" in low:
        buckets["hefei"].append(info)
    if "PCG" in cls or "pcg" in low:
        buckets["pcg"].append(info)
    if "white" in low or "facade" in low or "mass" in low:
        buckets["white"].append(info)
    if "hall" in low or "extrusion" in low or "chinese" in low:
        buckets["hall"].append(info)

    if cls == "StaticMeshActor":
        d_old = (loc - old).size()
        d_tgt = (loc - target).size()
        if d_old < 150000.0:  # 1.5 km
            buckets["static_near_old"].append(info)
        if d_tgt < 150000.0:
            buckets["static_near_target"].append(info)

log("total_actors %d" % count)
for key, rows in buckets.items():
    log("bucket %s count=%d" % (key, len(rows)))
    for row in rows[:25]:
        log("  sample %s %s" % (key, row))
log("DONE")
