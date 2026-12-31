# -*- coding: utf-8 -*-
"""Twenty real white masses, split into residential, office, and retail rows.

Each mass keeps its footprint plate and a lifted body. The skin follows the
use: balcony slabs for housing, a curtain wall for offices, shopfronts for retail.
"""
import csv
import math
import os
import time
import traceback

import unreal

ANCHOR = "ShushanSmallestUnit_Extrusion"
ANCHOR_PACKAGES = (
    "/Game/__ExternalActors__/GameMap/GameMap/5/C3/WE3RB76OZE0X4KXTGHK3W8",
    "/Game/__ExternalActors__/GameMap/GameMap/9/Y3/HEOF152S1JO84IG2PTY4TR",
)
PREFIX = "ShushanUse"
VOLUME_LABEL = "ShushanUseFacadePCG"
ASSET_DIR = "/Game/PCG/ShushanBuildings"
TABLE_PATH = ASSET_DIR + "/DT_ShushanUseFacades"
GRAPH_PATH = ASSET_DIR + "/PCG_ShushanUseFacades"
CUBE_PATH = "/Engine/BasicShapes/Cube"
CSV_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\district_facade_rows.csv"
WALL_PATH = ASSET_DIR + "/M_ModWall"
GLASS_PATH = ASSET_DIR + "/M_ModGlass"
METAL_PATH = ASSET_DIR + "/M_ModMetal"
STONE_PATH = ASSET_DIR + "/M_ModStone"
ACCENT_PATH = ASSET_DIR + "/M_ModAccent"
COLUMNS = (
    "Name", "Transform", "Density", "BoundsMin", "BoundsMax", "Color", "Steepness", "Seed", "MetadataEntry",
)
WALL, GLASS, METAL, STONE, ACCENT = 1, 2, 3, 4, 5
IDENT = (0.0, 0.0, 0.0, 1.0)
GROUND_CM = -209.0
GAP_M = 12.0
ROW_SHIFT_M = -90.0
# length, depth, height, index in buildings_points.bin
RESIDENTIAL = (
    ("res1", 27.30, 12.06, 18.00),
    ("res2", 45.88, 11.60, 18.00),
    ("res3", 30.89, 14.50, 35.00),
    ("res4", 48.00, 13.26, 36.00),
    ("res5", 16.82, 16.73, 36.00),
    ("res6", 25.86, 21.24, 36.00),
    ("res7", 16.01, 13.29, 108.00),
    ("res8", 26.66, 17.83, 120.00),
)
OFFICE = (
    ("off1", 50.83, 39.14, 60.00),
    ("off2", 36.50, 22.29, 72.00),
    ("off3", 32.53, 32.03, 108.00),
    ("off4", 49.44, 34.09, 120.00),
    ("off5", 59.18, 49.74, 168.00),
    ("off6", 65.93, 45.95, 198.00),
)
RETAIL = (
    ("shop1", 40.05, 13.14, 6.00),
    ("shop2", 42.07, 10.21, 12.00),
    ("shop3", 79.95, 19.57, 12.00),
    ("shop4", 36.50, 36.22, 12.00),
    ("shop5", 50.04, 33.64, 12.00),
    ("shop6", 76.73, 41.75, 12.00),
)
ROWS = (
    ("office", OFFICE, 62.0, 16.0),
    ("res", RESIDENTIAL, 120.0, 12.0),
    ("shop", RETAIL, 176.0, 14.0),
)


def _log(text):
    unreal.log("SHUSHAN_USE " + text)


def _warn(text):
    unreal.log_warning("SHUSHAN_USE " + text)


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _qnorm(q):
    x, y, z, w = q
    length = math.sqrt(x * x + y * y + z * z + w * w) or 1.0
    return (x / length, y / length, z / length, w / length)


def _qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return _qnorm((
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    ))


def _qrot(q, v):
    x, y, z, w = q
    vx, vy, vz = v
    tx = 2.0 * (y * vz - z * vy)
    ty = 2.0 * (z * vx - x * vz)
    tz = 2.0 * (x * vy - y * vx)
    return (
        vx + w * tx + (y * tz - z * ty),
        vy + w * ty + (z * tx - x * tz),
        vz + w * tz + (x * ty - y * tx),
    )


def _quat(x, y, z, w):
    quat = unreal.Quat()
    quat.x = float(x)
    quat.y = float(y)
    quat.z = float(z)
    quat.w = float(w)
    return quat


def _rotator(quat):
    try:
        return unreal.MathLibrary.quat_rotator(quat)
    except Exception:
        return quat.rotator()


def _bays(length, spacing, cap):
    return max(2, min(cap, int(round(length / spacing))))


class _Builder(object):
    def __init__(self, name, origin, quat, sx, sy, sz):
        self.name = name
        self.origin = origin
        self.quat = quat
        self.sx = sx
        self.sy = sy
        self.sz = sz
        self.hx = sx * 50.0
        self.hy = sy * 50.0
        self.hz = sz * 50.0
        facing = _qrot(quat, (0.0, 1.0, 0.0))
        self.front = 1.0 if facing[1] > 0.0 else -1.0
        self.parts = []
        self.used = set()

    def add(self, name, x_cm, y_cm, z_cm, local_quat, scale, kind):
        unique = "%s_%s" % (self.name, name)
        serial = 2
        while unique in self.used:
            unique = "%s_%s_%d" % (self.name, name, serial)
            serial += 1
        self.used.add(unique)
        if self.front < 0.0:
            y_cm = -y_cm
            local_quat = (-local_quat[0], local_quat[1], local_quat[2], local_quat[3])
        ox, oy, oz = _qrot(self.quat, (x_cm, y_cm, z_cm))
        self.parts.append((
            unique,
            _qmul(self.quat, local_quat),
            (self.origin[0] + ox, self.origin[1] + oy, self.origin[2] + oz),
            scale,
            kind,
        ))

    def put(self, name, along_cm, out_cm, z_cm, scale, kind, along_x):
        yaw = (0.0, 0.0, math.sin(math.pi / 4.0), math.cos(math.pi / 4.0))
        if along_x:
            self.add(name, along_cm, out_cm, z_cm, IDENT, scale, kind)
        else:
            self.add(name, out_cm, along_cm, z_cm, yaw, scale, kind)

    def skin(self, sign, half_cm, thick_m, proud=10.0):
        return sign * (half_cm + proud - thick_m * 50.0)


def _plates(build, floors, floor_m, overhang):
    z0 = -build.hz
    thick = 0.24
    last = floors
    for index in range(floors + 1):
        level = z0 + index * floor_m * 100.0
        if index == 0:
            z = level + thick * 50.0
        elif index == last:
            z = level - thick * 50.0
        else:
            z = level - 14.0
        build.add(
            "plate_%d" % index,
            0.0,
            0.0,
            z,
            IDENT,
            (build.sx + overhang * 2.0, build.sy + overhang * 2.0, thick),
            ACCENT,
        )


def _parapet(build, height_m):
    z = build.hz + height_m * 40.0
    build.put("para_f", 0.0, build.skin(1.0, build.hy, 0.16, 8.0), z, (build.sx, 0.16, height_m), STONE, True)
    build.put("para_b", 0.0, build.skin(-1.0, build.hy, 0.16, 8.0), z, (build.sx, 0.16, height_m), STONE, True)
    build.put("para_l", 0.0, build.skin(-1.0, build.hx, 0.16, 8.0), z, (build.sy, 0.16, height_m), STONE, False)
    build.put("para_r", 0.0, build.skin(1.0, build.hx, 0.16, 8.0), z, (build.sy, 0.16, height_m), STONE, False)


def _balcony_bay(build, tag, along, sign, half, z, width, along_x):
    depth = 0.9
    build.put(tag + "_d", along, sign * (half + 16.0 + depth * 50.0), z, (width, depth, 0.1), ACCENT, along_x)
    front = sign * (half + 16.0 + depth * 100.0 - 4.0)
    build.put(tag + "_r", along, front, z + 92.0, (width * 0.96, 0.04, 0.05), METAL, along_x)
    build.put(tag + "_g", along, front, z + 48.0, (width * 0.9, 0.02, 0.72), GLASS, along_x)


def _housing_face(build, tag, sign, along_x, length, half, floors, floor_m, bays, rich, balconies):
    z0 = -build.hz
    bay = length / float(bays)
    pier = min(0.42, bay * 0.16)
    win = max(0.8, bay - pier)
    total_h = floors * floor_m
    mid = z0 + total_h * 50.0
    face = build.skin(sign, half, 0.18)
    for index in range(bays + 1):
        along = (-length * 0.5 + index * bay) * 100.0
        build.put("%s_p_%d" % (tag, index), along, face, mid, (pier, 0.2, total_h), STONE, along_x)
    band_h = max(0.5, floor_m * 0.32)
    glass_h = max(0.85, floor_m - band_h)
    for floor in range(floors):
        base = z0 + floor * floor_m * 100.0
        build.put(
            "%s_d_%d" % (tag, floor),
            0.0,
            face,
            base + band_h * 38.0,
            (length, 0.18, band_h * 0.62),
            STONE if floor == 0 else WALL,
            along_x,
        )
        gz = base + band_h * 100.0 + glass_h * 50.0
        if balconies == "row" and floor > 0:
            _balcony_bay(build, "%s_row_%d" % (tag, floor), 0.0, sign, half, base + 12.0, length * 0.86, along_x)
        for bay_index in range(bays):
            along = (-length * 0.5 + (bay_index + 0.5) * bay) * 100.0
            name = "%s_%d_%d" % (tag, floor, bay_index)
            build.put(name, along, build.skin(sign, half, 0.03, 2.0), gz, (win * 0.8, 0.03, glass_h * 0.8), GLASS, along_x)
            build.put(name + "s", along, build.skin(sign, half, 0.1, 16.0), gz - glass_h * 44.0, (win * 0.92, 0.16, 0.08), ACCENT, along_x)
            if rich:
                build.put(name + "h", along, build.skin(sign, half, 0.06, 14.0), gz + glass_h * 42.0, (win * 0.86, 0.08, 0.07), METAL, along_x)
            if balconies == "bay" and floor > 0:
                _balcony_bay(build, name + "c", along, sign, half, base + 12.0, win * 0.74, along_x)


def _residential(build):
    floors = max(4, int(round(build.sz / 3.0)))
    floor_m = build.sz / float(floors)
    tall = build.sz >= 70.0
    cap = 5 if tall else 8
    front_bays = _bays(build.sx, 4.0, cap)
    end_bays = _bays(build.sy, 4.4, 4 if not tall else 3)
    mode = "row" if tall else "bay"
    _housing_face(build, "f", 1.0, True, build.sx, build.hy, floors, floor_m, front_bays, not tall, mode)
    _housing_face(build, "b", -1.0, True, build.sx, build.hy, floors, floor_m, front_bays, False, None)
    _housing_face(build, "l", -1.0, False, build.sy, build.hx, floors, floor_m, end_bays, False, None)
    _housing_face(build, "r", 1.0, False, build.sy, build.hx, floors, floor_m, end_bays, False, None)
    _plates(build, floors, floor_m, 0.36)
    _parapet(build, 0.7)


def _curtain(build, tag, sign, along, length, half, z0, base_h, shaft_h):
    face = build.skin(sign, half, 0.16)
    build.put(tag + "_base", 0.0, face, z0 + base_h * 50.0, (length, 0.2, base_h), STONE, along)
    glass_z = z0 + base_h * 100.0 + shaft_h * 50.0
    build.put(tag + "_glass", 0.0, build.skin(sign, half, 0.04, 3.0), glass_z, (length * 0.96, 0.04, shaft_h * 0.98), GLASS, along)
    bays = _bays(length, 3.2, 16)
    bay = length / float(bays)
    for index in range(bays + 1):
        along_cm = (-length * 0.5 + index * bay) * 100.0
        build.put(
            "%s_fin_%d" % (tag, index),
            along_cm,
            build.skin(sign, half, 0.08, 18.0),
            glass_z,
            (0.1, 0.22, shaft_h),
            METAL,
            along,
        )
    bands = max(4, int(round(shaft_h / 4.0)))
    for index in range(bands):
        z = z0 + base_h * 100.0 + (index + 1) * shaft_h * 100.0 / float(bands + 1)
        build.put("%s_belt_%d" % (tag, index), 0.0, face, z, (length, 0.16, 0.18), METAL, along)


def _office(build):
    base_h = min(9.0, max(4.8, build.sz * 0.07))
    crown_h = min(14.0, max(6.0, build.sz * 0.06))
    shaft_h = max(8.0, build.sz - base_h - crown_h)
    z0 = -build.hz
    for sign, tag, along, length, half in (
        (1.0, "f", True, build.sx, build.hy),
        (-1.0, "b", True, build.sx, build.hy),
        (-1.0, "l", False, build.sy, build.hx),
        (1.0, "r", False, build.sy, build.hx),
    ):
        if length >= 24.0:
            _curtain(build, tag, sign, along, length, half, z0, base_h, shaft_h)
        else:
            face = build.skin(sign, half, 0.2)
            build.put(tag + "_solid", 0.0, face, 0.0, (length, 0.2, build.sz), STONE, along)
            build.put(
                tag + "_slot",
                0.0,
                build.skin(sign, half, 0.04, 16.0),
                z0 + base_h * 100.0 + shaft_h * 50.0,
                (1.6, 0.04, shaft_h * 0.9),
                GLASS,
                along,
            )
    entry_h = min(5.4, base_h * 0.78)
    build.put("entry", 0.0, build.skin(1.0, build.hy, 0.05, 30.0), z0 + entry_h * 50.0, (4.2, 0.05, entry_h), GLASS, True)
    build.put("entry_head", 0.0, build.skin(1.0, build.hy, 0.12, 34.0), z0 + entry_h * 100.0 + 8.0, (6.4, 0.16, 0.16), METAL, True)
    build.put("entry_canopy", 0.0, build.skin(1.0, build.hy, 1.6, 96.0), z0 + entry_h * 100.0 + 30.0, (8.0, 1.6, 0.08), METAL, True)
    crown_z = build.hz - crown_h * 50.0
    build.add("crown", 0.0, 0.0, crown_z, IDENT, (build.sx * 0.82, build.sy * 0.82, crown_h * 0.9), GLASS)
    build.add("crown_cap", 0.0, 0.0, build.hz + 6.0, IDENT, (build.sx * 0.9, build.sy * 0.9, 0.16), METAL)
    floors = max(8, int(round(build.sz / 4.0)))
    _plates(build, floors, build.sz / float(floors), 0.18)
    _parapet(build, 0.45)


def _shop_front(build, tag, sign, along_x, length, half, z0, ground_h, upper_floors, floor_m, doors):
    bays = _bays(length, 7.2, 10)
    bay = length / float(bays)
    pier = 0.48
    win = max(1.4, bay - pier)
    for index in range(bays + 1):
        along = (-length * 0.5 + index * bay) * 100.0
        build.put("%s_p_%d" % (tag, index), along, build.skin(sign, half, 0.36, 16.0), 0.0, (pier, 0.42, build.sz), STONE, along_x)
    shop_h = max(2.6, ground_h * 0.78)
    for index in range(bays):
        along = (-length * 0.5 + (index + 0.5) * bay) * 100.0
        name = "%s_%d" % (tag, index)
        build.put(name, along, build.skin(sign, half, 0.04, 6.0), z0 + shop_h * 50.0 + 16.0, (win * 0.88, 0.04, shop_h), GLASS, along_x)
        build.put(name + "h", along, build.skin(sign, half, 0.08, 18.0), z0 + ground_h * 100.0 - 16.0, (win * 0.92, 0.1, 0.1), METAL, along_x)
        if doors:
            build.put(name + "d", along, build.skin(sign, half, 0.04, 22.0), z0 + 115.0, (1.15, 0.04, 2.3), GLASS, along_x)
        for floor in range(upper_floors):
            base = z0 + ground_h * 100.0 + floor * floor_m * 100.0
            build.put(
                "%s_u_%d_%d" % (tag, floor, index),
                along,
                build.skin(sign, half, 0.04, 5.0),
                base + floor_m * 58.0,
                (win * 0.84, 0.04, floor_m * 0.38),
                GLASS,
                along_x,
            )
            build.put(
                "%s_s_%d_%d" % (tag, floor, index),
                along,
                build.skin(sign, half, 0.08, 14.0),
                base + floor_m * 28.0,
                (win * 0.9, 0.12, 0.08),
                ACCENT,
                along_x,
            )
    canopy_z = z0 + ground_h * 100.0 + 10.0
    build.put(tag + "_canopy", 0.0, sign * (half + 18.0 + 80.0), canopy_z, (length + 0.6, 1.7, 0.08), METAL, along_x)
    build.put(tag + "_sign", 0.0, build.skin(sign, half, 0.06, 24.0), canopy_z - 30.0, (length * 0.94, 0.06, 0.46), ACCENT, along_x)


def _shop_back(build, tag, sign, along_x, length, half):
    build.put(tag + "_wall", 0.0, build.skin(sign, half, 0.2), 0.0, (length, 0.2, build.sz), WALL, along_x)
    build.put(
        tag + "_strip",
        0.0,
        build.skin(sign, half, 0.04, 6.0),
        build.hz * 0.25,
        (length * 0.72, 0.04, max(0.6, build.sz * 0.16)),
        GLASS,
        along_x,
    )


def _retail(build):
    z0 = -build.hz
    mall = build.sy >= 22.0
    if build.sz <= 8.0:
        ground_h = build.sz * 0.82
        upper_floors = 0
        floor_m = 3.2
    else:
        ground_h = min(5.0, build.sz * 0.46)
        upper = build.sz - ground_h
        upper_floors = 1 if upper < 5.5 else 2
        floor_m = upper / float(upper_floors)
    _shop_front(build, "f", 1.0, True, build.sx, build.hy, z0, ground_h, upper_floors, floor_m, True)
    if mall:
        _shop_front(build, "b", -1.0, True, build.sx, build.hy, z0, ground_h, upper_floors, floor_m, True)
        _shop_front(build, "l", -1.0, False, build.sy, build.hx, z0, ground_h, upper_floors, floor_m, False)
        _shop_front(build, "r", 1.0, False, build.sy, build.hx, z0, ground_h, upper_floors, floor_m, False)
    else:
        _shop_back(build, "b", -1.0, True, build.sx, build.hy)
        _shop_back(build, "l", -1.0, False, build.sy, build.hx)
        _shop_back(build, "r", 1.0, False, build.sy, build.hx)
    levels = max(1, upper_floors + 1)
    _plates(build, levels, build.sz / float(levels), 0.48)
    _parapet(build, 0.55)


BUILDERS = {
    "res": _residential,
    "office": _office,
    "shop": _retail,
}


def _clear():
    doomed = []
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label().startswith(PREFIX):
            doomed.append(actor)
    for actor in doomed:
        _actors().destroy_actor(actor)
    return len(doomed)


def _material():
    path = ASSET_DIR + "/M_ShushanBuilding"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.EditorAssetLibrary.load_asset(path)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_ShushanBuilding", ASSET_DIR, unreal.Material, unreal.MaterialFactoryNew()
    )
    library = unreal.MaterialEditingLibrary
    color = library.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -280, 0)
    color.set_editor_property("constant", unreal.LinearColor(0.86, 0.87, 0.88, 1.0))
    library.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    library.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    return material


def _spawn(cube, material, label, location, quat, scale):
    actor = _actors().spawn_actor_from_class(
        unreal.StaticMeshActor,
        unreal.Vector(location[0], location[1], location[2]),
        _rotator(quat),
    )
    actor.set_actor_label(label)
    try:
        actor.set_folder_path("PCG")
    except Exception:
        pass
    actor.set_actor_scale3d(unreal.Vector(scale[0], scale[1], scale[2]))
    actor.set_actor_enable_collision(False)
    component = actor.static_mesh_component
    component.set_static_mesh(cube)
    component.set_material(0, material)
    try:
        component.set_editor_property("cast_shadow", False)
    except Exception:
        pass
    return actor


def _row_centers(widths, gap):
    span = sum(widths) + gap * (len(widths) - 1)
    cursor = ROW_SHIFT_M - span * 0.5
    centers = []
    for width in widths:
        centers.append(cursor + width * 0.5)
        cursor += width + gap
    return centers, span


def _write_csv(parts):
    os.makedirs(os.path.dirname(CSV_PATH), exist_ok=True)
    with open(CSV_PATH, "w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(COLUMNS)
        for name, rot, loc, scale, kind in parts:
            writer.writerow((
                name,
                "(Rotation=(X=%.7f,Y=%.7f,Z=%.7f,W=%.7f),Translation=(X=%.3f,Y=%.3f,Z=%.3f),Scale3D=(X=%.5f,Y=%.5f,Z=%.5f))"
                % (rot[0], rot[1], rot[2], rot[3], loc[0], loc[1], loc[2], scale[0], scale[1], scale[2]),
                "1.0",
                "(X=-1.000000,Y=-1.000000,Z=-1.000000)",
                "(X=1.000000,Y=1.000000,Z=1.000000)",
                "(X=1.000000,Y=1.000000,Z=1.000000,W=1.000000)",
                "0.5",
                str(int(kind)),
                "-1",
            ))


def _row_count(table):
    library = unreal.DataTableFunctionLibrary
    if hasattr(library, "get_data_table_row_names"):
        return len(library.get_data_table_row_names(table))
    return -1


def _import_table():
    if unreal.EditorAssetLibrary.does_asset_exist(TABLE_PATH):
        unreal.EditorAssetLibrary.delete_asset(TABLE_PATH)
    unreal.EditorAssetLibrary.make_directory(ASSET_DIR)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", CSV_PATH)
    task.set_editor_property("destination_path", ASSET_DIR)
    task.set_editor_property("destination_name", "DT_ShushanUseFacades")
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    factory = unreal.CSVImportFactory()
    settings = factory.get_editor_property("automated_import_settings")
    settings.set_editor_property("import_row_struct", unreal.PCGPoint.static_struct())
    settings.set_editor_property("import_type", unreal.CSVImportType.ECSV_DATA_TABLE)
    factory.set_editor_property("automated_import_settings", settings)
    task.set_editor_property("factory", factory)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    table = unreal.EditorAssetLibrary.load_asset(TABLE_PATH)
    if table is None or _row_count(table) <= 0:
        raise RuntimeError("district table import failed")
    unreal.EditorAssetLibrary.save_loaded_asset(table)
    return table


def _add_node(graph, settings_class):
    result = graph.add_node_of_type(settings_class)
    if isinstance(result, tuple):
        return result[0], result[1] if len(result) > 1 else None
    return result, None


def _surface(asset_name, path, color, roughness):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        found = unreal.EditorAssetLibrary.load_asset(path)
        if found is not None:
            return found
    unreal.EditorAssetLibrary.make_directory(ASSET_DIR)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        asset_name, ASSET_DIR, unreal.Material, unreal.MaterialFactoryNew()
    )
    try:
        material.set_editor_property("two_sided", True)
    except Exception:
        pass
    library = unreal.MaterialEditingLibrary
    base = library.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -300, 0)
    base.set_editor_property("constant", unreal.LinearColor(color[0], color[1], color[2], 1.0))
    library.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = library.create_material_expression(material, unreal.MaterialExpressionConstant, -300, 160)
    rough.set_editor_property("r", roughness)
    library.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    library.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    return material


def _build_graph(table, materials):
    if unreal.EditorAssetLibrary.does_asset_exist(GRAPH_PATH):
        unreal.EditorAssetLibrary.delete_asset(GRAPH_PATH)
    graph = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "PCG_ShushanUseFacades", ASSET_DIR, unreal.PCGGraph, unreal.PCGGraphFactory()
    )
    source, source_settings = _add_node(graph, unreal.PCGLoadDataTableSettings)
    source_settings.set_editor_property("data_table", table)
    transfer, transfer_settings = _add_node(graph, unreal.PCGAttributeTransferSettings)
    helpers = unreal.PCGAttributePropertySelectorBlueprintHelpers
    source_base = helpers.set_attribute_name(unreal.PCGAttributePropertyInputSelector(), unreal.Name("Transform"))
    source_selector = unreal.PCGAttributePropertyInputSelector()
    source_selector.import_text(source_base.export_text())
    target_base = helpers.set_point_property(unreal.PCGAttributePropertyOutputSelector(), unreal.PCGPointProperties.TRANSFORM)
    target_selector = unreal.PCGAttributePropertyOutputSelector()
    target_selector.import_text(target_base.export_text())
    transfer_settings.set_editor_property("source_attribute_property", source_selector)
    transfer_settings.set_editor_property("target_attribute_property", target_selector)
    output = graph.get_output_node()
    graph.remove_edge(graph.get_input_node(), "Out", output, "Out")
    graph.add_edge(source, "Out", transfer, "Source")
    graph.add_edge(source, "Out", transfer, "Target")
    for seed, material in materials:
        point_filter, filter_settings = _add_node(graph, unreal.PCGPointFilterSettings)
        filter_settings.set_editor_property("operator", unreal.PCGPointFilterOperator.EQUAL)
        helpers = unreal.PCGAttributePropertySelectorBlueprintHelpers
        base = helpers.set_attribute_name(unreal.PCGAttributePropertyInputSelector(), unreal.Name("Seed"))
        selector = unreal.PCGAttributePropertyInputSelector()
        selector.import_text(base.export_text())
        filter_settings.set_editor_property("target_attribute", selector)
        try:
            filter_settings.set_editor_property("use_constant_threshold", True)
        except Exception:
            filter_settings.set_editor_property("b_use_constant_threshold", True)
        constant = unreal.PCGMetadataTypesConstantStruct()
        constant.set_editor_property("type", unreal.PCGMetadataTypes.INTEGER32)
        constant.set_editor_property("int32_value", int(seed))
        filter_settings.set_editor_property("attribute_types", constant)
        graph.add_edge(transfer, "Out", point_filter, "In")
        spawner, spawner_settings = _add_node(graph, unreal.PCGStaticMeshSpawnerSettings)
        spawner_settings.set_mesh_selector_type(unreal.PCGMeshSelectorWeighted)
        mesh = unreal.EditorAssetLibrary.load_asset(CUBE_PATH)
        descriptor = unreal.SoftISMComponentDescriptor()
        descriptor.set_editor_property("static_mesh", mesh)
        descriptor.set_editor_property("override_materials", [material])
        try:
            descriptor.set_editor_property("cast_shadow", False)
        except Exception:
            pass
        entry = unreal.PCGMeshSelectorWeightedEntry()
        entry.set_editor_property("descriptor", descriptor)
        entry.set_editor_property("weight", 1)
        selector = spawner_settings.get_editor_property("mesh_selector_parameters")
        selector.set_editor_property("mesh_entries", [entry])
        graph.add_edge(point_filter, "InsideFilter", spawner, "In")
        graph.add_edge(spawner, "Out", output, "Out")
    unreal.EditorAssetLibrary.save_loaded_asset(graph)
    return graph


def _spawn_volume(graph, origin):
    existing = None
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label() == VOLUME_LABEL:
            existing = actor
            break
    rotation = unreal.Rotator()
    if existing is None or existing.get_class().get_name() != "PCGVolume":
        if existing is not None:
            _actors().destroy_actor(existing)
        existing = _actors().spawn_actor_from_class(
            unreal.PCGVolume, unreal.Vector(origin[0], origin[1], origin[2]), rotation
        )
        existing.set_actor_label(VOLUME_LABEL)
    else:
        try:
            existing.detach_from_actor(
                unreal.DetachmentRule.KEEP_WORLD,
                unreal.DetachmentRule.KEEP_WORLD,
                unreal.DetachmentRule.KEEP_WORLD,
            )
        except Exception:
            pass
        existing.set_actor_location(unreal.Vector(origin[0], origin[1], origin[2]), False, False)
    existing.set_actor_scale3d(unreal.Vector(1.0, 1.0, 1.0))
    try:
        existing.set_folder_path("PCG")
    except Exception:
        pass
    existing.set_actor_enable_collision(False)
    component = existing.get_editor_property("pcg_component")
    try:
        component.set_editor_property("is_component_partitioned", False)
    except Exception:
        pass
    try:
        component.set_editor_property("activated", True)
    except Exception:
        pass
    component.set_graph(graph)
    try:
        component.set_editor_property("generation_trigger", unreal.PCGComponentGenerationTrigger.GENERATE_ON_DEMAND)
    except Exception:
        pass
    component.generate_local(True)
    return existing


def _instance_count(actor):
    total = 0
    seen = set()
    for comp in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
        path = comp.get_path_name()
        if path in seen:
            continue
        seen.add(path)
        total += int(comp.get_instance_count())
    return total


def _hide_masses():
    for actor in _actors().get_all_level_actors():
        label = actor.get_actor_label()
        if label.startswith(PREFIX + "_") and label.endswith("_Mass"):
            try:
                actor.static_mesh_component.set_static_mesh(None)
            except Exception as exc:
                _warn("hide %s" % exc)


def _frame(origin, quat, span_cm):
    forward = _qrot(quat, (0.0, 1.0, 0.0))
    if forward[1] < 0.0:
        forward = (-forward[0], -forward[1], -forward[2])
    distance = max(26000.0, span_cm * 0.72)
    target = unreal.Vector(origin[0], origin[1], origin[2] + 2800.0)
    camera = unreal.Vector(
        origin[0] + forward[0] * distance,
        origin[1] + forward[1] * distance,
        origin[2] + 5200.0,
    )
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    editor.set_level_viewport_camera_info(camera, unreal.MathLibrary.find_look_at_rotation(camera, target))


def _unregister():
    handle = getattr(unreal, "_shushan_use_handle", None)
    if not handle:
        return
    unregister = getattr(unreal, "unregister_slate_post_tick_callback", None)
    if unregister is None:
        import _unreal_slate
        unregister = _unreal_slate.unregister_slate_post_tick_callback
    try:
        unregister(handle)
    except Exception:
        pass
    unreal._shushan_use_handle = None


def _on_tick(_delta):
    actor = getattr(unreal, "_shushan_use_actor", None)
    started = getattr(unreal, "_shushan_use_started", None)
    expected = getattr(unreal, "_shushan_use_expected", 0)
    if actor is None or started is None:
        return
    frame = getattr(unreal, "_shushan_use_frame", 0) + 1
    unreal._shushan_use_frame = frame
    if frame % 8 != 0:
        return
    try:
        count = _instance_count(actor)
    except Exception as exc:
        _log("FAILED count %s" % exc)
        _unregister()
        return
    if count == expected and expected > 0:
        try:
            for comp in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
                try:
                    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                except Exception:
                    pass
            component = actor.get_editor_property("pcg_component")
            try:
                component.set_editor_property("regenerate_in_editor", False)
            except Exception:
                pass
            _hide_masses()
            _frame(
                getattr(unreal, "_shushan_use_origin"),
                getattr(unreal, "_shushan_use_quat"),
                getattr(unreal, "_shushan_use_span"),
            )
            unreal.EditorLevelLibrary.save_current_level()
            _log("READY parts %d" % count)
        except Exception as exc:
            _log("FAILED finish %s\n%s" % (exc, traceback.format_exc()))
        _unregister()
        return
    if time.time() - started > 180.0:
        _log("FAILED instances %d expected %d" % (count, expected))
        _unregister()


def _find_labeled(label):
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label() == label:
            return actor
    return None


def _load_partition():
    try:
        unreal.load_module("WorldPartitionEditor")
    except Exception as exc:
        _warn("module %s" % exc)
    cls = getattr(unreal, "WorldPartitionEditorSubsystem", None)
    if cls is None:
        _log("no world partition editor class")
        return
    subsystem = unreal.get_editor_subsystem(cls)
    names = [name for name in dir(subsystem) if name.lower().startswith("load")]
    _log("wp " + " ".join(names))
    box = unreal.Box(
        unreal.Vector(-180000.0, 170000.0, -50000.0),
        unreal.Vector(-80000.0, 260000.0, 40000.0),
    )
    for name in names:
        fn = getattr(subsystem, name)
        try:
            fn(box)
            _log("boxed " + name)
            return
        except TypeError:
            pass
        except Exception as exc:
            _warn("%s %s" % (name, exc))
        try:
            fn()
            _log("called " + name)
            return
        except TypeError:
            pass
        except Exception as exc:
            _warn("%s %s" % (name, exc))


def _ensure_anchor():
    anchor = _find_labeled(ANCHOR)
    if anchor is not None:
        return anchor
    for path in ANCHOR_PACKAGES:
        try:
            unreal.EditorAssetLibrary.load_asset(path)
        except Exception as exc:
            _warn("load %s" % exc)
    anchor = _find_labeled(ANCHOR)
    if anchor is not None:
        _log("anchor loaded from package")
        return anchor
    _load_partition()
    anchor = _find_labeled(ANCHOR)
    if anchor is None:
        labels = []
        for actor in _actors().get_all_level_actors():
            label = actor.get_actor_label()
            if label.startswith("Shushan"):
                labels.append(label)
        _log("visible " + ", ".join(sorted(labels)[:40]))
    return anchor


FALLBACK_ORIGIN = (-132729.578125, 215207.78125, -23772.521484375)
FALLBACK_QUAT = (0.0, 0.0, -1.0, 0.0008)


def setup():
    anchor = _ensure_anchor()
    if anchor is None:
        _log("anchor missing, using saved extrusion transform")
        origin = FALLBACK_ORIGIN
        quat = _qnorm(FALLBACK_QUAT)
    else:
        xform = anchor.get_actor_transform()
        origin = (xform.translation.x, xform.translation.y, xform.translation.z)
        rotation = xform.rotation
        quat = _qnorm((rotation.x, rotation.y, rotation.z, rotation.w))
    unreal_quat = _quat(quat[0], quat[1], quat[2], quat[3])
    removed = _clear()
    material = _material()
    cube = unreal.EditorAssetLibrary.load_asset(CUBE_PATH)
    parts = []
    counts = []
    centroid = [0.0, 0.0, 0.0]
    used = 0
    min_x = None
    max_x = None
    plate_z = GROUND_CM + 15.0
    for kind, specs, y_m, gap in ROWS:
        centers, span = _row_centers([item[1] for item in specs], gap)
        _log("%s span %.0f m" % (kind, span))
        builder_fn = BUILDERS[kind]
        for (name, sx, sy, sz), center in zip(specs, centers):
            x_cm = center * 100.0
            y_cm = y_m * 100.0
            ox, oy, oz = _qrot(quat, (x_cm, y_cm, plate_z))
            _spawn(
                cube, material, "%s_%s_Footprint" % (PREFIX, name),
                (origin[0] + ox, origin[1] + oy, origin[2] + oz), unreal_quat, (sx, sy, 0.3),
            )
            mass_z = GROUND_CM + GAP_M * 100.0 + sz * 50.0
            ox, oy, oz = _qrot(quat, (x_cm, y_cm, mass_z))
            mass_origin = (origin[0] + ox, origin[1] + oy, origin[2] + oz)
            _spawn(cube, material, "%s_%s_Mass" % (PREFIX, name), mass_origin, unreal_quat, (sx, sy, sz))
            build = _Builder(name, mass_origin, quat, sx, sy, sz)
            builder_fn(build)
            parts.extend(build.parts)
            counts.append("%s %d" % (name, len(build.parts)))
            used += 1
            centroid[0] += mass_origin[0]
            centroid[1] += mass_origin[1]
            centroid[2] += mass_origin[2]
            min_x = mass_origin[0] if min_x is None else min(min_x, mass_origin[0])
            max_x = mass_origin[0] if max_x is None else max(max_x, mass_origin[0])
    _log("removed %d parts %d (%s)" % (removed, len(parts), ", ".join(counts)))
    _write_csv(parts)
    table = _import_table()
    materials = (
        (WALL, _surface("M_ModWall", WALL_PATH, (0.78, 0.78, 0.76), 0.8)),
        (GLASS, _surface("M_ModGlass", GLASS_PATH, (0.45, 0.62, 0.7), 0.15)),
        (METAL, _surface("M_ModMetal", METAL_PATH, (0.22, 0.24, 0.26), 0.35)),
        (STONE, _surface("M_ModStone", STONE_PATH, (0.55, 0.54, 0.5), 0.9)),
        (ACCENT, _surface("M_ModAccent", ACCENT_PATH, (0.7, 0.68, 0.62), 0.75)),
    )
    graph = _build_graph(table, materials)
    volume = _spawn_volume(graph, (centroid[0] / used, centroid[1] / used, centroid[2] / used))
    unreal._shushan_use_actor = volume
    unreal._shushan_use_started = time.time()
    unreal._shushan_use_expected = len(parts)
    unreal._shushan_use_origin = (centroid[0] / used, centroid[1] / used, centroid[2] / used)
    unreal._shushan_use_quat = quat
    unreal._shushan_use_span = abs(max_x - min_x) + 6000.0
    unreal._shushan_use_frame = 0
    register = getattr(unreal, "register_slate_post_tick_callback", None)
    if register is None:
        import _unreal_slate
        register = _unreal_slate.register_slate_post_tick_callback
    unreal._shushan_use_handle = register(_on_tick)
    _log("generating %d" % len(parts))


setup()
