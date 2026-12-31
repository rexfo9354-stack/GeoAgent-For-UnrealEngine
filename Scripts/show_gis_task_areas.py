# -*- coding: utf-8 -*-
"""Draw GIS task-area polygons from /dev-api/mag/spatial/list into the editor scene."""
import json
import math
import os
import unreal

DATA = r"D:\UrealEngie\gameBaseFatapro\Saved\gis_task_areas.json"
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\gis_task_areas_status.txt"
PREFIX = "GisTaskArea"

LON0 = math.radians(117.17079)
LAT0 = math.radians(31.84059)
H0 = 284.0
A = 6378137.0
F = 1.0 / 298.257223563
E2 = F * (2.0 - F)

COLORS = {
    "project_area": (0.345, 0.651, 1.0),
    "restricted_zone": (0.973, 0.318, 0.286),
    "flight_level": (0.62, 0.66, 0.70),
    "safety_boundary": (0.25, 0.82, 1.0),
    "flyable_zone": (0.0, 0.90, 0.46),
    "em_sensitive_zone": (0.70, 0.53, 1.0),
    "building": (0.90, 0.90, 0.92),
}


def log(msg):
    unreal.log("GISAREA " + str(msg))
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


open(STATUS, "w", encoding="utf-8").write("")
payload = json.load(open(DATA, encoding="utf-8"))
areas = payload["areas"]
log("areas %d" % len(areas))

subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
removed = 0
for actor in list(subsystem.get_all_level_actors()):
    try:
        label = actor.get_actor_label() or ""
    except Exception:
        continue
    if label.startswith(PREFIX):
        subsystem.destroy_actor(actor)
        removed += 1
log("removed %d" % removed)

cube = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cube")
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
base_mat = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/BasicShapeMaterial")
materials = {}


def material_for(obj_type):
    if obj_type in materials:
        return materials[obj_type]
    rgb = COLORS.get(obj_type, (0.49, 0.78, 1.0))
    mid = None
    if base_mat is not None:
        try:
            mid = unreal.MaterialLibrary.create_dynamic_material_instance(world, base_mat)
            color = unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0)
            for param in ("Color", "BaseColor", "color"):
                try:
                    mid.set_vector_parameter_value(param, color)
                except Exception:
                    pass
        except Exception as exc:
            log("material %s" % exc)
            mid = None
    materials[obj_type] = mid
    return mid


def spawn_mesh(label, location, rotation, scale, obj_type):
    actor = subsystem.spawn_actor_from_class(unreal.StaticMeshActor, location, rotation)
    actor.set_actor_label(label)
    try:
        actor.set_folder_path("GIS任务区域")
    except Exception:
        pass
    comp = actor.static_mesh_component
    comp.set_static_mesh(cube)
    comp.set_world_scale3d(scale)
    try:
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    except Exception:
        pass
    mat = material_for(obj_type)
    if mat is not None:
        try:
            comp.set_material(0, mat)
        except Exception:
            pass
    return actor


walls = 0
labels = 0
near_sum = [0.0, 0.0, 0.0]
near_n = 0
for area in areas:
    alt_min = float(area.get("altMin") or 0.0)
    alt_max = float(area.get("altMax") or 0.0)
    if alt_max < alt_min:
        alt_min, alt_max = alt_max, alt_min
    if alt_max - alt_min < 8.0:
        alt_max = alt_min + 20.0
    obj_type = area.get("objType") or "project_area"
    name = area.get("name") or str(area.get("id"))
    area_id = area.get("id")
    cx = cy = cz = 0.0
    count = 0
    edge_i = 0
    for ring in area.get("rings") or []:
        pts = []
        for lon, lat in ring:
            x0, y0, z0 = to_cm(lon, lat, alt_min)
            x1, y1, z1 = to_cm(lon, lat, alt_max)
            pts.append(((x0, y0, z0), (x1, y1, z1)))
            cx += x0
            cy += y0
            cz += (z0 + z1) * 0.5
            count += 1
        if len(pts) >= 2 and pts[0][0] == pts[-1][0]:
            pts = pts[:-1]
        for i, bottom_top in enumerate(pts):
            nxt = pts[(i + 1) % len(pts)]
            ax, ay, az = bottom_top[0]
            bx, by, bz = nxt[0]
            length = math.hypot(bx - ax, by - ay)
            if length < 50.0:
                continue
            z_lo = bottom_top[0][2]
            z_hi = bottom_top[1][2]
            height = max(200.0, abs(z_hi - z_lo))
            mid = unreal.Vector((ax + bx) * 0.5, (ay + by) * 0.5, (z_lo + z_hi) * 0.5)
            rot = unreal.MathLibrary.find_look_at_rotation(
                unreal.Vector(ax, ay, z_lo), unreal.Vector(bx, by, z_lo)
            )
            rot.pitch = 0.0
            rot.roll = 0.0
            scale = unreal.Vector(length / 100.0, 1.2, height / 100.0)
            spawn_mesh("%s_%s_w%d" % (PREFIX, area_id, edge_i), mid, rot, scale, obj_type)
            walls += 1
            edge_i += 1
    if count:
        center = unreal.Vector(cx / count, cy / count, cz / count)
        if abs(center.x) < 3000000.0 and abs(center.y) < 3000000.0:
            near_sum[0] += center.x
            near_sum[1] += center.y
            near_sum[2] += center.z
            near_n += 1
        text_actor = subsystem.spawn_actor_from_class(unreal.TextRenderActor, center, unreal.Rotator(0, 180, 0))
        text_actor.set_actor_label("%s_%s_name" % (PREFIX, area_id))
        try:
            text_actor.set_folder_path("GIS任务区域")
        except Exception:
            pass
        try:
            comp = text_actor.get_component_by_class(unreal.TextRenderComponent)
            comp.set_editor_property("text", name)
            comp.set_editor_property("world_size", 12000.0)
            comp.set_editor_property("horizontal_alignment", unreal.HorizTextAligment.EHTA_CENTER)
            rgb = COLORS.get(obj_type, (0.8, 0.95, 1.0))
            comp.set_editor_property("text_render_color", unreal.Color(int(rgb[0] * 255), int(rgb[1] * 255), int(rgb[2] * 255), 255))
        except Exception as exc:
            log("label %s %s" % (name, exc))
        labels += 1

if near_n:
    focus = unreal.Vector(near_sum[0] / near_n, near_sum[1] / near_n, near_sum[2] / near_n + 80000.0)
    look = unreal.MathLibrary.find_look_at_rotation(focus, unreal.Vector(near_sum[0] / near_n, near_sum[1] / near_n, near_sum[2] / near_n))
    try:
        unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(focus, look)
    except Exception as exc:
        log("camera %s" % exc)

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    saved = True
except Exception as exc:
    saved = False
    log("save %s" % exc)

log("READY walls=%d labels=%d near=%d saved=%s" % (walls, labels, near_n, saved))
