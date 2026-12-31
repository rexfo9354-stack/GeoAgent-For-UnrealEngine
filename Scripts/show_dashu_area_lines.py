# -*- coding: utf-8 -*-
"""Replace Dashu Mountain GIS volumes with a wireframe of debug lines."""
import json
import math
import unreal

DATA = r"D:\UrealEngie\gameBaseFatapro\Saved\gis_task_areas.json"
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\dashu_area_lines_status.txt"
PREFIX = "GisTaskArea"

LON0 = math.radians(117.17079)
LAT0 = math.radians(31.84059)
H0 = 284.0
A = 6378137.0
F = 1.0 / 298.257223563
E2 = F * (2.0 - F)
LINE_LIFE = 86400.0
LINE_THICK = 14.0

COLORS = {
    "project_area": (0.345, 0.651, 1.0),
    "restricted_zone": (0.973, 0.318, 0.286),
    "flight_level": (0.78, 0.82, 0.86),
    "safety_boundary": (0.25, 0.82, 1.0),
    "flyable_zone": (0.0, 0.90, 0.46),
    "em_sensitive_zone": (0.70, 0.53, 1.0),
    "building": (0.90, 0.90, 0.92),
}


def log(msg):
    unreal.log("DASHULINE " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def ecef(lon_deg, lat_deg, h):
    lon = math.radians(lon_deg)
    lat = math.radians(lat_deg)
    s = math.sin(lat)
    n = A / math.sqrt(1.0 - E2 * s * s)
    return (
        (n + h) * math.cos(lat) * math.cos(lon),
        (n + h) * math.cos(lat) * math.sin(lon),
        (n * (1.0 - E2) + h) * s,
    )


ORIGIN = ecef(117.17079, 31.84059, H0)


def to_cm(lon, lat, h):
    x, y, z = ecef(lon, lat, h)
    dx, dy, dz = x - ORIGIN[0], y - ORIGIN[1], z - ORIGIN[2]
    east = -math.sin(LON0) * dx + math.cos(LON0) * dy
    north = (
        -math.sin(LAT0) * math.cos(LON0) * dx
        - math.sin(LAT0) * math.sin(LON0) * dy
        + math.cos(LAT0) * dz
    )
    up = math.cos(LAT0) * math.cos(LON0) * dx + math.cos(LAT0) * math.sin(LON0) * dy + math.sin(LAT0) * dz
    return east * 100.0, -north * 100.0, up * 100.0


def ring_points(ring, alt):
    pts = []
    for lon, lat in ring:
        pts.append(to_cm(lon, lat, alt))
    if len(pts) >= 2:
        a, b = pts[0], pts[-1]
        if abs(a[0] - b[0]) < 1.0 and abs(a[1] - b[1]) < 1.0 and abs(a[2] - b[2]) < 1.0:
            pts = pts[:-1]
    return pts


open(STATUS, "w", encoding="utf-8").write("")
payload = json.load(open(DATA, encoding="utf-8"))
areas = [area for area in payload["areas"] if str(area.get("name") or "").startswith("大蜀山")]
log("dashu %d" % len(areas))
ids = {str(area.get("id")) for area in areas}

subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
removed = 0
for actor in list(subsystem.get_all_level_actors()):
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
    except Exception:
        continue
    if cls != "StaticMeshActor" or not label.startswith(PREFIX + "_"):
        continue
    area_id = label.split("_")[1] if "_" in label else ""
    if area_id in ids:
        subsystem.destroy_actor(actor)
        removed += 1
log("removed_mesh %d" % removed)

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
try:
    unreal.SystemLibrary.flush_persistent_debug_lines(world)
    log("flushed")
except Exception as exc:
    log("flush %s" % exc)

drawn = 0
for area in areas:
    alt_min = float(area.get("altMin") or 0.0)
    alt_max = float(area.get("altMax") or 0.0)
    if alt_max < alt_min:
        alt_min, alt_max = alt_max, alt_min
    rgb = COLORS.get(area.get("objType") or "", (0.49, 0.78, 1.0))
    color = unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0)
    for ring in area.get("rings") or []:
        bottom = ring_points(ring, alt_min)
        top = ring_points(ring, alt_max)
        n = min(len(bottom), len(top))
        if n < 2:
            continue
        for i in range(n):
            j = (i + 1) % n
            pairs = (
                (bottom[i], bottom[j]),
                (top[i], top[j]),
                (bottom[i], top[i]),
            )
            for a, b in pairs:
                if math.dist(a, b) < 50.0:
                    continue
                unreal.SystemLibrary.draw_debug_line(
                    world,
                    unreal.Vector(*a),
                    unreal.Vector(*b),
                    color,
                    LINE_LIFE,
                    LINE_THICK,
                )
                drawn += 1
    log("area %s lines_so_far %d" % (area.get("name"), drawn))

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    saved = True
except Exception as exc:
    saved = False
    log("save %s" % exc)

log("READY lines=%d removed=%d saved=%s" % (drawn, removed, saved))
