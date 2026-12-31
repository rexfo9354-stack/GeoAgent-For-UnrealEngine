# -*- coding: utf-8 -*-
"""Replace GIS area meshes with translucent light walls matching the gis-map extrusion."""
import json
import math
import unreal

DATA = r"D:\UrealEngie\gameBaseFatapro\Saved\gis_task_areas.json"
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\gis_lightwall_status.txt"
MAT_DIR = "/Game/GIS"
MAT_PATH = MAT_DIR + "/M_GisLightWall"

LON0 = math.radians(117.17079)
LAT0 = math.radians(31.84059)
H0 = 284.0
A = 6378137.0
F = 1.0 / 298.257223563
E2 = F * (2.0 - F)

# Same colors the gis-map uses when it extrudes a polygon.
COLORS = {
    "restricted_zone": (0xF8 / 255.0, 0x51 / 255.0, 0x49 / 255.0),
    "temp_restricted_zone": (0xF0 / 255.0, 0x88 / 255.0, 0x3E / 255.0),
    "military_zone": (0xBC / 255.0, 0x8C / 255.0, 1.0),
    "safety_boundary": (0xF7 / 255.0, 0x78 / 255.0, 0xBA / 255.0),
    "em_sensitive_zone": (0xE3 / 255.0, 0xB3 / 255.0, 0x41 / 255.0),
    "geo_fence": (0xF8 / 255.0, 0x51 / 255.0, 0x49 / 255.0),
    "flight_level": (0xA3 / 255.0, 0x71 / 255.0, 0xF7 / 255.0),
    "coverage_cell": (0x3F / 255.0, 0xB9 / 255.0, 0x50 / 255.0),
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
    unreal.log("LIGHTWALL " + str(msg))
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


def ring_at(ring, alt):
    pts = [to_cm(lon, lat, alt) for lon, lat in ring]
    if len(pts) >= 2:
        a, b = pts[0], pts[-1]
        if abs(a[0] - b[0]) < 1.0 and abs(a[1] - b[1]) < 1.0:
            pts = pts[:-1]
    return pts


def inset_pts(pts, meters):
    if len(pts) < 3 or meters <= 0.0:
        return pts
    cx = sum(p[0] for p in pts) / len(pts)
    cy = sum(p[1] for p in pts) / len(pts)
    shift = meters * 100.0
    out = []
    for x, y, z in pts:
        dx, dy = x - cx, y - cy
        dist = math.hypot(dx, dy)
        if dist <= shift + 200.0:
            out.append((x, y, z))
            continue
        scale = (dist - shift) / dist
        out.append((cx + dx * scale, cy + dy * scale, z))
    return out


def axis_rect(pts):
    if len(pts) != 4:
        return False
    for i in range(4):
        a = pts[i]
        b = pts[(i + 1) % 4]
        if abs(a[0] - b[0]) > 300.0 and abs(a[1] - b[1]) > 300.0:
            return False
    return True


def node(material, library, cls, x, y):
    return library.create_material_expression(material, cls, x, y)


def link(library, src, dst, dst_pin, src_pin=""):
    ok = library.connect_material_expressions(src, src_pin, dst, dst_pin)
    if not ok:
        log("link fail %s -> %s.%s" % (src.get_class().get_name(), dst.get_class().get_name(), dst_pin))
    return ok


def const(material, library, value, x, y):
    expr = node(material, library, unreal.MaterialExpressionConstant, x, y)
    expr.set_editor_property("r", float(value))
    return expr


def ensure_material(library):
    unreal.EditorAssetLibrary.make_directory(MAT_DIR)
    if unreal.EditorAssetLibrary.does_asset_exist(MAT_PATH):
        mat = unreal.EditorAssetLibrary.load_asset(MAT_PATH)
        for _ in range(8):
            if library.get_num_material_expressions(mat) <= 0:
                break
            library.delete_all_material_expressions(mat)
        log("cleared expressions %d" % library.get_num_material_expressions(mat))
    else:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        mat = tools.create_asset("M_GisLightWall", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    def mask_z(src, x, y):
        masked = node(mat, library, unreal.MaterialExpressionComponentMask, x, y)
        masked.set_editor_property("r", False)
        masked.set_editor_property("g", False)
        masked.set_editor_property("b", True)
        masked.set_editor_property("a", False)
        link(library, src, masked, "")
        return masked

    world_pos = node(mat, library, unreal.MaterialExpressionWorldPosition, -1100, 0)
    actor_pos = node(mat, library, unreal.MaterialExpressionActorPositionWS, -1100, 180)
    bounds = node(mat, library, unreal.MaterialExpressionObjectBounds, -1100, 360)
    delta = node(mat, library, unreal.MaterialExpressionSubtract, -700, 40)
    link(library, mask_z(world_pos, -900, 0), delta, "A")
    link(library, mask_z(actor_pos, -900, 180), delta, "B")
    divided = node(mat, library, unreal.MaterialExpressionDivide, -480, 40)
    link(library, delta, divided, "A")
    link(library, mask_z(bounds, -700, 360), divided, "B")
    shifted = node(mat, library, unreal.MaterialExpressionAdd, -280, 40)
    link(library, divided, shifted, "A")
    shifted.set_editor_property("const_b", 0.5)
    height = node(mat, library, unreal.MaterialExpressionSaturate, -80, 40)
    link(library, shifted, height, "")
    up = node(mat, library, unreal.MaterialExpressionSubtract, 40, 0)
    up.set_editor_property("const_a", 1.0)
    link(library, height, up, "B")

    wall_op = node(mat, library, unreal.MaterialExpressionAdd, 260, 80)
    wall_op.set_editor_property("const_a", 0.18)
    fade_mul = node(mat, library, unreal.MaterialExpressionMultiply, 40, 120)
    fade_mul.set_editor_property("const_a", 0.82)
    link(library, up, fade_mul, "B")
    link(library, fade_mul, wall_op, "B")

    wall_glow = node(mat, library, unreal.MaterialExpressionAdd, 260, 260)
    wall_glow.set_editor_property("const_a", 0.35)
    glow_mul = node(mat, library, unreal.MaterialExpressionMultiply, 40, 300)
    glow_mul.set_editor_property("const_a", 1.45)
    link(library, up, glow_mul, "B")
    link(library, glow_mul, wall_glow, "B")

    opacity = node(mat, library, unreal.MaterialExpressionScalarParameter, -200, 420)
    opacity.set_editor_property("parameter_name", "Opacity")
    opacity.set_editor_property("default_value", 0.32)
    gradient = node(mat, library, unreal.MaterialExpressionScalarParameter, -200, 560)
    gradient.set_editor_property("parameter_name", "Gradient")
    gradient.set_editor_property("default_value", 1.0)
    color = node(mat, library, unreal.MaterialExpressionVectorParameter, -200, 700)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(0.345, 0.651, 1.0, 1.0))

    base_wall = node(mat, library, unreal.MaterialExpressionMultiply, 480, 160)
    link(library, opacity, base_wall, "A")
    link(library, wall_op, base_wall, "B")
    opacity_body = node(mat, library, unreal.MaterialExpressionLinearInterpolate, 700, 80)
    link(library, opacity, opacity_body, "A")
    link(library, base_wall, opacity_body, "B")
    link(library, gradient, opacity_body, "Alpha")

    glow_body = node(mat, library, unreal.MaterialExpressionLinearInterpolate, 700, 280)
    glow_body.set_editor_property("const_a", 0.9)
    link(library, wall_glow, glow_body, "B")
    link(library, gradient, glow_body, "Alpha")

    fres = node(mat, library, unreal.MaterialExpressionFresnel, 480, 480)
    fres.set_editor_property("exponent", 2.2)
    fres.set_editor_property("base_reflect_fraction", 0.05)
    fres_op = node(mat, library, unreal.MaterialExpressionMultiply, 700, 480)
    fres_op.set_editor_property("const_b", 0.22)
    link(library, fres, fres_op, "A")
    opacity_sum = node(mat, library, unreal.MaterialExpressionAdd, 900, 200)
    link(library, opacity_body, opacity_sum, "A")
    link(library, fres_op, opacity_sum, "B")
    opacity_out = node(mat, library, unreal.MaterialExpressionSaturate, 1100, 200)
    link(library, opacity_sum, opacity_out, "")

    emis_body = node(mat, library, unreal.MaterialExpressionMultiply, 920, 360)
    link(library, color, emis_body, "A")
    link(library, glow_body, emis_body, "B")
    fres_strength = node(mat, library, unreal.MaterialExpressionMultiply, 700, 640)
    fres_strength.set_editor_property("const_b", 1.15)
    link(library, fres, fres_strength, "A")
    fres_color = node(mat, library, unreal.MaterialExpressionMultiply, 920, 560)
    link(library, color, fres_color, "A")
    link(library, fres_strength, fres_color, "B")
    emissive = node(mat, library, unreal.MaterialExpressionAdd, 1120, 420)
    link(library, emis_body, emissive, "A")
    link(library, fres_color, emissive, "B")

    library.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    library.connect_material_property(opacity_out, "", unreal.MaterialProperty.MP_OPACITY)
    library.recompile_material(mat)
    library.layout_material_expressions(mat)
    unreal.EditorAssetLibrary.save_asset(MAT_PATH, only_if_is_dirty=False)
    return mat


def ensure_instance(library, parent, key, rgb, opacity, gradient):
    name = "MI_GisLight_%s_%s" % (key, "wall" if gradient >= 0.5 else "cap")
    path = MAT_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        inst = unreal.EditorAssetLibrary.load_asset(path)
    else:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        inst = tools.create_asset(name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    library.set_material_instance_parent(inst, parent)
    library.set_material_instance_vector_parameter_value(inst, "Color", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    library.set_material_instance_scalar_parameter_value(inst, "Opacity", float(opacity))
    library.set_material_instance_scalar_parameter_value(inst, "Gradient", float(gradient))
    unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    return inst


def style_for(obj_type):
    rgb = COLORS.get(obj_type, DEFAULT_COLOR)
    opacity = 0.38 if obj_type in STRONG else 0.28
    key = obj_type if obj_type in COLORS else "default"
    return key, rgb, opacity


open(STATUS, "w", encoding="utf-8").write("")
library = unreal.MaterialEditingLibrary
parent = ensure_material(library)
if globals().get("LIGHTWALL_MATERIAL_ONLY"):
    log("material rebuilt")
if not globals().get('LIGHTWALL_MATERIAL_ONLY'):
    log("material ready")

    instances = {}
    payload = json.load(open(DATA, encoding="utf-8"))
    areas = payload["areas"]
    for area in areas:
        key, rgb, opacity = style_for(area.get("objType") or "")
        if key not in instances:
            instances[key] = (
                ensure_instance(library, parent, key, rgb, opacity, 1.0),
                ensure_instance(library, parent, key, rgb, opacity, 0.0),
            )
    log("instances %d" % len(instances))

    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    removed = 0
    for actor in list(subsystem.get_all_level_actors()):
        try:
            label = actor.get_actor_label() or ""
            cls = actor.get_class().get_name()
        except Exception:
            continue
        if cls == "StaticMeshActor" and (label.startswith("GisTaskArea_") or label.startswith("GisLightWall_")):
            subsystem.destroy_actor(actor)
            removed += 1
        elif label.startswith("GisLightWall_"):
            subsystem.destroy_actor(actor)
            removed += 1
    log("removed %d" % removed)

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    try:
        unreal.SystemLibrary.flush_persistent_debug_lines(world)
    except Exception as exc:
        log("flush %s" % exc)

    cube = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cube")
    walls = 0
    caps = 0


    def spawn(label, location, rotation, scale, material):
        actor = subsystem.spawn_actor_from_class(unreal.StaticMeshActor, location, rotation)
        actor.set_actor_label(label)
        try:
            actor.set_folder_path("GIS任务区域")
        except Exception:
            pass
        comp = actor.static_mesh_component
        comp.set_static_mesh(cube)
        comp.set_world_scale3d(scale)
        comp.set_material(0, material)
        try:
            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        except Exception:
            pass
        try:
            comp.set_cast_shadow(False)
        except Exception:
            pass
        try:
            comp.set_editor_property("affect_distance_field_lighting", False)
        except Exception:
            pass
        return actor


    for area in areas:
        alt_min = float(area.get("altMin") or 0.0)
        alt_max = float(area.get("altMax") or 0.0)
        if alt_max < alt_min:
            alt_min, alt_max = alt_max, alt_min
        if alt_max < alt_min + 8.0:
            alt_max = alt_min + 8.0
        key, _rgb, _opacity = style_for(area.get("objType") or "")
        wall_mat, cap_mat = instances[key]
        area_id = area.get("id")
        shift = (int(area_id) % 9) * 5.0
        edge_i = 0
        for ring in area.get("rings") or []:
            bottom = inset_pts(ring_at(ring, alt_min), shift)
            top = inset_pts(ring_at(ring, alt_max), shift)
            count = min(len(bottom), len(top))
            if count < 2:
                continue
            for i in range(count):
                j = (i + 1) % count
                ax, ay, az = bottom[i]
                bx, by, bz = bottom[j]
                length = math.hypot(bx - ax, by - ay)
                if length < 80.0:
                    continue
                z_lo = bottom[i][2]
                z_hi = top[i][2]
                height = max(200.0, abs(z_hi - z_lo))
                mid = unreal.Vector((ax + bx) * 0.5, (ay + by) * 0.5, (z_lo + z_hi) * 0.5)
                rot = unreal.MathLibrary.find_look_at_rotation(
                    unreal.Vector(ax, ay, z_lo), unreal.Vector(bx, by, z_lo)
                )
                rot.pitch = 0.0
                rot.roll = 0.0
                spawn(
                    "GisLightWall_%s_w%d" % (area_id, edge_i),
                    mid,
                    rot,
                    unreal.Vector(length / 100.0, 2.5, height / 100.0),
                    wall_mat,
                )
                walls += 1
                edge_i += 1
            if axis_rect(bottom):
                xs = [p[0] for p in bottom]
                ys = [p[1] for p in bottom]
                z_top = top[0][2]
                span_x = max(xs) - min(xs)
                span_y = max(ys) - min(ys)
                if span_x > 100.0 and span_y > 100.0:
                    spawn(
                        "GisLightWall_%s_top" % area_id,
                        unreal.Vector((min(xs) + max(xs)) * 0.5, (min(ys) + max(ys)) * 0.5, z_top),
                        unreal.Rotator(0.0, 0.0, 0.0),
                        unreal.Vector(span_x / 100.0, span_y / 100.0, 2.0),
                        cap_mat,
                    )
                    caps += 1

    try:
        unreal.EditorLoadingAndSavingUtils.save_current_level()
        saved = True
    except Exception as exc:
        saved = False
        log("save %s" % exc)

    log("READY walls=%d caps=%d removed=%d saved=%s" % (walls, caps, removed, saved))
