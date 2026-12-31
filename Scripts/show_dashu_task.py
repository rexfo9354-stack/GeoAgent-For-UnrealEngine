# -*- coding: utf-8 -*-
"""Draw the GIS-map task from the live mag-proxy, using the page's own extrusion style.

Geometry, names, altitudes and corridor width all come from the API.
MAP-DS-2026-1201 is only the task key shown on the page, not stored coordinates.
"""
import json
import math
import urllib.request
import unreal

API = "http://127.0.0.1:5500/mag-proxy"
TASK_CODE = "MAP-DS-2026-1201"
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\dashu_task_status.txt"
MAT_DIR = "/Game/GIS"
MAT_PATH = MAT_DIR + "/M_GisLightWall"
PREFIX = "GisTask"

LON0 = math.radians(117.17079)
LAT0 = math.radians(31.84059)
H0 = 284.0
EARTH_A = 6378137.0
EARTH_F = 1.0 / 298.257223563
EARTH_E2 = EARTH_F * (2.0 - EARTH_F)

# Colors used by the gis-map 3D extrusion, not a copy of the coordinates.
COLORS = {
    "restricted_zone": (0xF8 / 255.0, 0x51 / 255.0, 0x49 / 255.0),
    "temp_restricted_zone": (0xF0 / 255.0, 0x88 / 255.0, 0x3E / 255.0),
    "military_zone": (0xBC / 255.0, 0x8C / 255.0, 1.0),
    "safety_boundary": (0xF7 / 255.0, 0x78 / 255.0, 0xBA / 255.0),
    "em_sensitive_zone": (0xE3 / 255.0, 0xB3 / 255.0, 0x41 / 255.0),
    "geo_fence": (0xF8 / 255.0, 0x51 / 255.0, 0x49 / 255.0),
    "flight_level": (0xA3 / 255.0, 0x71 / 255.0, 0xF7 / 255.0),
    "coverage_cell": (0x3F / 255.0, 0xB9 / 255.0, 0x50 / 255.0),
    "airway_corridor": (0x3F / 255.0, 0xB9 / 255.0, 0x50 / 255.0),
    "operation_route": (0xD2 / 255.0, 0x99 / 255.0, 0x22 / 255.0),
    "airport_point": (0x3F / 255.0, 0xB9 / 255.0, 0x50 / 255.0),
    "map_note": (1.0, 1.0, 1.0),
}
STRONG = {
    "restricted_zone",
    "temp_restricted_zone",
    "military_zone",
    "safety_boundary",
    "em_sensitive_zone",
    "geo_fence",
}
DEFAULT_COLOR = (0x58 / 255.0, 0xA6 / 255.0, 1.0)


def log(msg):
    unreal.log("TASKVIEW " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def api_get(path):
    with urllib.request.urlopen(API + path, timeout=20) as resp:
        payload = json.loads(resp.read().decode("utf-8"))
    if payload.get("code") != 200:
        raise RuntimeError("%s -> %s" % (path, payload.get("msg")))
    return payload.get("data")


def ecef(lon_deg, lat_deg, h):
    lon = math.radians(lon_deg)
    lat = math.radians(lat_deg)
    s = math.sin(lat)
    n = EARTH_A / math.sqrt(1.0 - EARTH_E2 * s * s)
    return (
        (n + h) * math.cos(lat) * math.cos(lon),
        (n + h) * math.cos(lat) * math.sin(lon),
        (n * (1.0 - EARTH_E2) + h) * s,
    )


ORIGIN = ecef(117.17079, 31.84059, H0)


def to_cm(lon, lat, h):
    x, y, z = ecef(float(lon), float(lat), float(h))
    dx, dy, dz = x - ORIGIN[0], y - ORIGIN[1], z - ORIGIN[2]
    east = -math.sin(LON0) * dx + math.cos(LON0) * dy
    north = (
        -math.sin(LAT0) * math.cos(LON0) * dx
        - math.sin(LAT0) * math.sin(LON0) * dy
        + math.cos(LAT0) * dz
    )
    up = math.cos(LAT0) * math.cos(LON0) * dx + math.cos(LAT0) * math.sin(LON0) * dy + math.sin(LAT0) * dz
    return east * 100.0, -north * 100.0, up * 100.0


def parse_geom(raw):
    if isinstance(raw, str):
        return json.loads(raw)
    return raw or {}


def parse_attrs(raw):
    if isinstance(raw, str) and raw.strip():
        try:
            return json.loads(raw)
        except Exception:
            return {}
    return raw if isinstance(raw, dict) else {}


def ring_of(geom, alt):
    coords = geom.get("coordinates") or []
    ring = coords[0] if geom.get("type") == "Polygon" else []
    pts = []
    for pair in ring:
        if isinstance(pair, (list, tuple)) and len(pair) >= 2:
            pts.append(to_cm(pair[0], pair[1], alt))
    if len(pts) >= 2:
        a, b = pts[0], pts[-1]
        if abs(a[0] - b[0]) < 1.0 and abs(a[1] - b[1]) < 1.0:
            pts = pts[:-1]
    return pts


def line_of(geom, alt):
    pts = []
    for pair in geom.get("coordinates") or []:
        if isinstance(pair, (list, tuple)) and len(pair) >= 2:
            height = pair[2] if len(pair) > 2 else alt
            pts.append(to_cm(pair[0], pair[1], height))
    return pts


def axis_rect(pts):
    if len(pts) != 4:
        return False
    for i in range(4):
        a = pts[i]
        b = pts[(i + 1) % 4]
        if abs(a[0] - b[0]) > 300.0 and abs(a[1] - b[1]) > 300.0:
            return False
    return True


def style_of(obj_type):
    rgb = COLORS.get(obj_type, DEFAULT_COLOR)
    # Area rectangles: previous 0.26 / 0.34, transparency reduced another 30%.
    opacity = 0.538 if obj_type in STRONG else 0.482
    return obj_type if obj_type in COLORS else "default", rgb, opacity


def glass_for(library, parent, key, rgb, opacity):
    name = "MI_GisGlass_%s" % key
    path = MAT_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        inst = unreal.EditorAssetLibrary.load_asset(path)
    else:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        inst = tools.create_asset(
            name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()
        )
    library.set_material_instance_parent(inst, parent)
    library.set_material_instance_vector_parameter_value(
        inst, "Color", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0)
    )
    library.set_material_instance_scalar_parameter_value(inst, "Opacity", float(opacity))
    library.set_material_instance_scalar_parameter_value(inst, "Gradient", 0.0)
    return inst


open(STATUS, "w", encoding="utf-8").write("")
missions = api_get("/mag/mission/list?pageNum=1&pageSize=50")
mission = next((row for row in (missions.get("rows") or []) if row.get("code") == TASK_CODE), None)
if mission is None:
    log("mission missing %s" % TASK_CODE)
    raise RuntimeError("mission missing")
project_id = mission.get("projectId")
log("mission %s project %s" % (mission.get("code"), project_id))

rows = []
page = 1
total = None
while page < 20:
    data = api_get("/mag/spatial/list?pageNum=%d&pageSize=100&projectId=%s" % (page, project_id))
    batch = data.get("rows") or []
    total = data.get("total", total)
    rows.extend(batch)
    if not batch or (total is not None and len(rows) >= int(total)):
        break
    page += 1
rows = [row for row in rows if row.get("status") != "deleted"]
log("spatial %d" % len(rows))

plans = api_get("/mag/plan/list?pageNum=1&pageSize=20&missionId=%s" % mission.get("id"))
plan_rows = [
    row for row in (plans.get("rows") or [])
    if row.get("missionId") == mission.get("id") and row.get("routeJson")
]
log("plans %d" % len(plan_rows))

library = unreal.MaterialEditingLibrary
parent = unreal.EditorAssetLibrary.load_asset(MAT_PATH)
if parent is None:
    raise RuntimeError("missing light wall material")
glasses = {}


def material_for(obj_type, opacity=None):
    key, rgb, default_opacity = style_of(obj_type)
    use_opacity = default_opacity if opacity is None else opacity
    slot = "%s_%d" % (key, int(use_opacity * 100))
    if slot not in glasses:
        glasses[slot] = glass_for(library, parent, slot, rgb, use_opacity)
    return glasses[slot]


subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
removed = 0
for actor in list(subsystem.get_all_level_actors()):
    try:
        label = actor.get_actor_label() or ""
    except Exception:
        continue
    if label.startswith("GisLightWall") or label.startswith("GisTaskArea") or label.startswith(PREFIX):
        subsystem.destroy_actor(actor)
        removed += 1
log("removed %d" % removed)

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
try:
    unreal.SystemLibrary.flush_persistent_debug_lines(world)
except Exception as exc:
    log("flush %s" % exc)

cube = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cube")
sphere = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Sphere")
counts = {"wall": 0, "slab": 0, "cap": 0, "ribbon": 0, "point": 0, "label": 0}
focus = None


def spawn_mesh(label, mesh, location, rotation, scale, material):
    actor = subsystem.spawn_actor_from_class(unreal.StaticMeshActor, location, rotation)
    actor.set_actor_label(label)
    try:
        actor.set_folder_path("GIS任务区域")
    except Exception:
        pass
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh)
    comp.set_world_scale3d(scale)
    comp.set_material(0, material)
    try:
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    except Exception:
        pass
    try:
        comp.set_cast_shadow(False)
        comp.set_editor_property("affect_distance_field_lighting", False)
    except Exception:
        pass
    return actor


def spawn_label(label, text, location, size, rgb):
    template = None
    for actor in subsystem.get_all_level_actors():
        if (actor.get_actor_label() or "") == "BP_POI5":
            template = actor
            break
    if template is None:
        raise RuntimeError("missing BP_POI5")
    actor = subsystem.spawn_actor_from_class(template.get_class(), location, unreal.Rotator(0.0, 0.0, 0.0))
    actor.set_actor_label(label)
    try:
        actor.set_folder_path("GIS任务区域")
    except Exception:
        pass
    display = template.get_editor_property("display")
    display.set_editor_property("display_name", str(text))
    display.set_editor_property("search_keywords", str(text))
    display.set_editor_property("associated_model", None)
    display.set_editor_property("hide_associated_model_on_fly_to", False)
    actor.set_editor_property("display", display)
    style = template.get_editor_property("text_style")
    style.set_editor_property("show_subtitle", False)
    style.set_editor_property("subtitle", "")
    actor.set_editor_property("text_style", style)
    actor.set_editor_property("status_icons", template.get_editor_property("status_icons"))
    actor.set_editor_property("camera", template.get_editor_property("camera"))
    actor.set_editor_property("marker_kind", template.get_editor_property("marker_kind"))
    actor.set_editor_property("marker_category", "")
    actor.refresh_marker_appearance()
    counts["label"] += 1
    return actor


def alt_pair(row):
    lo = float(row.get("altitudeMin") or 0.0)
    hi = float(row.get("altitudeMax") or 0.0)
    if hi < lo:
        lo, hi = hi, lo
    if hi < lo + 8.0:
        hi = lo + 8.0
    return lo, hi


def add_segment(label, a, b, width_m, height_cm, material, kind):
    ax, ay, az = a
    bx, by, bz = b
    length = math.hypot(bx - ax, by - ay)
    if length < 80.0:
        return
    mid = unreal.Vector((ax + bx) * 0.5, (ay + by) * 0.5, (az + bz) * 0.5)
    rot = unreal.MathLibrary.find_look_at_rotation(unreal.Vector(ax, ay, az), unreal.Vector(bx, by, bz))
    rot.pitch = 0.0
    rot.roll = 0.0
    spawn_mesh(
        label,
        cube,
        mid,
        rot,
        unreal.Vector(length / 100.0, max(0.8, width_m), max(1.0, height_cm / 100.0)),
        material,
    )
    counts[kind] += 1


def add_polygon(row):
    global focus
    geom = parse_geom(row.get("geometry"))
    lo, hi = alt_pair(row)
    bottom = ring_of(geom, lo)
    top = ring_of(geom, hi)
    count = min(len(bottom), len(top))
    if count < 3:
        return
    mat = material_for(row.get("objType") or "")
    area_id = row.get("id")
    if row.get("objType") == "flight_level" and axis_rect(bottom):
        xs = [p[0] for p in bottom]
        ys = [p[1] for p in bottom]
        z_lo = bottom[0][2]
        z_hi = top[0][2]
        spawn_mesh(
            "%s_%s_slab" % (PREFIX, area_id),
            cube,
            unreal.Vector((min(xs) + max(xs)) * 0.5, (min(ys) + max(ys)) * 0.5, (z_lo + z_hi) * 0.5),
            unreal.Rotator(0.0, 0.0, 0.0),
            unreal.Vector((max(xs) - min(xs)) / 100.0, (max(ys) - min(ys)) / 100.0, max(1.0, abs(z_hi - z_lo) / 100.0)),
            mat,
        )
        counts["slab"] += 1
        return
    for i in range(count):
        j = (i + 1) % count
        ax, ay, az = bottom[i]
        bx, by = bottom[j][0], bottom[j][1]
        z_hi = top[i][2]
        add_segment(
            "%s_%s_w%d" % (PREFIX, area_id, i),
            (ax, ay, (az + z_hi) * 0.5),
            (bx, by, (bottom[j][2] + top[j][2]) * 0.5),
            1.2,
            abs(z_hi - az),
            mat,
            "wall",
        )
    if axis_rect(bottom):
        xs = [p[0] for p in top]
        ys = [p[1] for p in top]
        spawn_mesh(
            "%s_%s_cap" % (PREFIX, area_id),
            cube,
            unreal.Vector((min(xs) + max(xs)) * 0.5, (min(ys) + max(ys)) * 0.5, top[0][2]),
            unreal.Rotator(0.0, 0.0, 0.0),
            unreal.Vector((max(xs) - min(xs)) / 100.0, (max(ys) - min(ys)) / 100.0, 1.2),
            mat,
        )
        counts["cap"] += 1
    if row.get("objType") == "project_area":
        focus = (
            sum(p[0] for p in bottom) / len(bottom),
            sum(p[1] for p in bottom) / len(bottom),
            sum(p[2] for p in top) / len(top),
        )


def add_corridor(row):
    geom = parse_geom(row.get("geometry"))
    lo, hi = alt_pair(row)
    attrs = parse_attrs(row.get("attrs"))
    width = float(attrs.get("width") or attrs.get("widthM") or 30.0)
    pts = line_of(geom, (lo + hi) * 0.5)
    low = line_of(geom, lo)
    high = line_of(geom, hi)
    mat = material_for(row.get("objType") or "airway_corridor", 0.42)
    for i in range(min(len(low), len(high)) - 1):
        z = (low[i][2] + high[i][2]) * 0.5
        z2 = (low[i + 1][2] + high[i + 1][2]) * 0.5
        add_segment(
            "%s_%s_c%d" % (PREFIX, row.get("id"), i),
            (pts[i][0], pts[i][1], z),
            (pts[i + 1][0], pts[i + 1][1], z2),
            width,
            abs(high[i][2] - low[i][2]),
            mat,
            "ribbon",
        )


def add_route(row, numbered):
    geom = parse_geom(row.get("geometry"))
    lo, hi = alt_pair(row)
    pts = line_of(geom, (lo + hi) * 0.5)
    mat = material_for("operation_route", 0.9)
    rgb = COLORS["operation_route"]
    for i in range(len(pts) - 1):
        add_segment(
            "%s_%s_r%d" % (PREFIX, row.get("id"), i),
            pts[i],
            pts[i + 1],
            12.0,
            250.0,
            mat,
            "ribbon",
        )
    if not numbered:
        return
    for i, pt in enumerate(pts, start=1):
        spawn_mesh(
            "%s_%s_p%d" % (PREFIX, row.get("id"), i),
            sphere,
            unreal.Vector(pt[0], pt[1], pt[2] + 800.0),
            unreal.Rotator(0.0, 0.0, 0.0),
            unreal.Vector(18.0, 18.0, 18.0),
            material_for("airport_point", 0.95),
        )
        counts["point"] += 1
        spawn_label(
            "%s_%s_n%d" % (PREFIX, row.get("id"), i),
            str(i),
            unreal.Vector(pt[0], pt[1], pt[2] + 4500.0),
            3800.0,
            rgb,
        )


def add_point(row):
    geom = parse_geom(row.get("geometry"))
    coords = geom.get("coordinates") or [0, 0]
    lo, hi = alt_pair(row)
    pt = to_cm(coords[0], coords[1], max(hi, 12.0))
    obj_type = row.get("objType") or "map_note"
    rgb = COLORS.get(obj_type, (1.0, 1.0, 1.0))
    if obj_type == "airport_point":
        spawn_mesh(
            "%s_%s_dot" % (PREFIX, row.get("id")),
            sphere,
            unreal.Vector(pt[0], pt[1], pt[2] + 1500.0),
            unreal.Rotator(0.0, 0.0, 0.0),
            unreal.Vector(28.0, 28.0, 28.0),
            material_for(obj_type, 0.95),
        )
        counts["point"] += 1
    spawn_label(
        "%s_%s_name" % (PREFIX, row.get("id")),
        str(row.get("name") or row.get("id")),
        unreal.Vector(pt[0], pt[1], pt[2] + 6000.0),
        6200.0,
        rgb if obj_type != "map_note" else (1.0, 0.95, 0.8),
    )


route_drawn = False
for row in rows:
    geom = parse_geom(row.get("geometry"))
    kind = geom.get("type")
    obj_type = row.get("objType") or ""
    if kind == "Polygon":
        add_polygon(row)
    elif kind == "LineString" and obj_type == "airway_corridor":
        add_corridor(row)
    elif kind == "LineString" and obj_type == "operation_route":
        add_route(row, True)
        route_drawn = True
    elif kind == "Point":
        add_point(row)
    else:
        log("skip %s %s" % (row.get("id"), kind))

if not route_drawn:
    for plan in plan_rows:
        route = parse_geom(plan.get("routeJson"))
        layer = str(plan.get("heightLayer") or "100")
        digits = "".join(ch for ch in layer if ch.isdigit())
        alt = float(digits or 100.0)
        add_route(
            {
                "id": "plan%s" % plan.get("id"),
                "objType": "operation_route",
                "geometry": route,
                "altitudeMin": alt,
                "altitudeMax": alt + 8.0,
            },
            True,
        )
        break

if focus:
    eye = unreal.Vector(focus[0] + 160000.0, focus[1] + 210000.0, focus[2] * 0.35 + 90000.0)
    look = unreal.MathLibrary.find_look_at_rotation(eye, unreal.Vector(focus[0], focus[1], focus[2] * 0.25))
    try:
        unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(eye, look)
    except Exception as exc:
        log("camera %s" % exc)
    for actor in subsystem.get_all_level_actors():
        label = actor.get_actor_label() or ""
        if not label.startswith(PREFIX) or actor.get_class().get_name() != "TextRenderActor":
            continue
        aim = unreal.MathLibrary.find_look_at_rotation(actor.get_actor_location(), eye)
        aim.roll = 0.0
        actor.set_actor_rotation(aim, False)

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    saved = True
except Exception as exc:
    saved = False
    log("save %s" % exc)

log(
    "READY walls=%d slabs=%d caps=%d ribbons=%d points=%d labels=%d removed=%d saved=%s"
    % (counts["wall"], counts["slab"], counts["cap"], counts["ribbon"], counts["point"], counts["label"], removed, saved)
)
