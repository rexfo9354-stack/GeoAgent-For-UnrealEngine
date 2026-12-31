# -*- coding: utf-8 -*-
"""Replace the extrusion facade with a three-bay Chinese timber hall.

Single-eave overhanging-gable hall (悬山): stone platform and steps, red
columns, lattice door and windows, two-tier bracket sets, tiled slopes,
bargeboards, and ridge ornaments. Parts are world-space PCG points on the
existing ShushanSmallestUnit_Extrusion volume.
"""
import csv
import math
import os
import time
import traceback

import unreal

ACTOR_LABEL = "ShushanSmallestUnit_Extrusion"
VOLUME_LABEL = "ShushanSmallestUnit_ExtrusionPCG"
ASSET_DIR = "/Game/PCG/ShushanBuildings"
TABLE_PATH = ASSET_DIR + "/DT_ShushanUnitExtrusion"
GRAPH_PATH = ASSET_DIR + "/PCG_ShushanUnitExtrusion"
CUBE_PATH = "/Engine/BasicShapes/Cube"
CSV_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\extrusion_rows.csv"
RED_PATH = ASSET_DIR + "/M_CnRed"
STONE_PATH = ASSET_DIR + "/M_CnStone"
TILE_PATH = ASSET_DIR + "/M_CnTile"
TIMBER_PATH = ASSET_DIR + "/M_CnTimber"
LATTICE_PATH = ASSET_DIR + "/M_CnLattice"
PAPER_PATH = ASSET_DIR + "/M_CnPaper"
COLUMNS = (
    "Name",
    "Transform",
    "Density",
    "BoundsMin",
    "BoundsMax",
    "Color",
    "Steepness",
    "Seed",
    "MetadataEntry",
)
RED, STONE, TILE, TIMBER, LATTICE, PAPER = 1, 2, 3, 4, 5, 6


def _log(text):
    unreal.log("SHUSHAN_UNIT_PCG " + text)


def _warn(text):
    unreal.log_warning("SHUSHAN_UNIT_PCG " + text)


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _find(label):
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label() == label:
            return actor
    return None


def _qnorm(q):
    x, y, z, w = q
    length = math.sqrt(x * x + y * y + z * z + w * w) or 1.0
    return (x / length, y / length, z / length, w / length)


def _qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return _qnorm(
        (
            aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz,
        )
    )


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


def _pitch(angle):
    half = angle * 0.5
    return (math.sin(half), 0.0, 0.0, math.cos(half))


def _yaw90():
    return (0.0, 0.0, math.sin(math.pi / 4.0), math.cos(math.pi / 4.0))


def _hall(origin, quat, prefix="hall", size=1.0, shift_x=0.0):
    facing = _qrot(quat, (0.0, 1.0, 0.0))
    door_sign = 1.0 if facing[1] > 0.0 else -1.0
    outward = _qrot(quat, (0.0, door_sign, 0.0))
    ground = -209.0
    ident = (0.0, 0.0, 0.0, 1.0)
    yaw = _yaw90()
    bay = 235.0
    xs = (-1.5 * bay, -0.5 * bay, 0.5 * bay, 1.5 * bay)
    front_y = 158.0
    back_y = -158.0
    plat = -135.0
    col_h = 345.0
    col_top = plat + 20.0 + col_h
    beam_top = col_top + 36.0
    plate_top = beam_top + 12.0
    eave_z = plate_top + 46.0
    eave_y = front_y + 125.0
    rise = 158.0
    ridge_z = eave_z + rise
    pitch = math.atan2(rise, eave_y)
    front_q = _pitch(-pitch)
    back_q = _pitch(pitch)
    parts = []
    used = set()

    def add(name, x_cm, y_cm, z_cm, local_quat, scale, kind):
        unique = name
        serial = 2
        while unique in used:
            unique = "%s_%d" % (name, serial)
            serial += 1
        used.add(unique)
        y_cm = y_cm * door_sign
        if door_sign < 0.0:
            local_quat = (-local_quat[0], local_quat[1], local_quat[2], local_quat[3])
        x_cm = x_cm * size + shift_x
        y_cm = y_cm * size
        z_cm = ground + (z_cm - ground) * size
        scale = (scale[0] * size, scale[1] * size, scale[2] * size)
        ox, oy, oz = _qrot(quat, (x_cm, y_cm, z_cm))
        parts.append(
            (
                "%s_%s" % (prefix, unique),
                _qmul(quat, local_quat),
                (origin[0] + ox, origin[1] + oy, origin[2] + oz),
                scale,
                kind,
            )
        )

    def beam_run(tag, x0, x1, y, z, height, depth, kind):
        add(
            tag,
            (x0 + x1) * 0.5,
            y,
            z,
            ident,
            (abs(x1 - x0) / 100.0, depth, height),
            kind,
        )

    add("step_low", 0.0, 0.0, plat - 62.0, ident, (8.7, 5.15, 0.24), STONE)
    add("step_mid", 0.0, 0.0, plat - 38.0, ident, (8.15, 4.65, 0.24), STONE)
    add("podium", 0.0, 0.0, plat - 12.0, ident, (7.65, 4.15, 0.24), STONE)
    for index in range(4):
        top = plat - 12.0 - index * 15.0
        add(
            "stair_%d" % index,
            0.0,
            230.0 + index * 34.0,
            top - 8.0,
            ident,
            (2.35, 0.34, 0.16),
            STONE,
        )

    for ix, x in enumerate(xs):
        for iy, y in enumerate((back_y, front_y)):
            tag = "%d%d" % (ix, iy)
            add("base_%s" % tag, x, y, plat + 10.0, ident, (0.52, 0.52, 0.20), STONE)
            add("col_%s" % tag, x, y, plat + 20.0 + col_h * 0.5, ident, (0.30, 0.30, col_h / 100.0), RED)
            add("cap_%s" % tag, x, y, col_top + 4.0, ident, (0.40, 0.40, 0.10), TIMBER)

    for index in range(3):
        beam_run("lintel_f_%d" % index, xs[index], xs[index + 1], front_y, col_top + 18.0, 0.36, 0.24, TIMBER)
        beam_run("lintel_b_%d" % index, xs[index], xs[index + 1], back_y, col_top + 18.0, 0.36, 0.24, TIMBER)
        add(
            "queti_f_%d" % index,
            (xs[index] + xs[index + 1]) * 0.5,
            front_y,
            col_top - 16.0,
            ident,
            (0.42, 0.18, 0.22),
            TIMBER,
        )
    for x, tag in ((xs[0], "l"), (xs[-1], "r")):
        add("lintel_s_%s" % tag, x, 0.0, col_top + 18.0, yaw, (3.05, 0.24, 0.36), TIMBER)
    add("plate_f", 0.0, front_y, beam_top + 6.0, ident, (7.35, 0.32, 0.12), TIMBER)
    add("plate_b", 0.0, back_y, beam_top + 6.0, ident, (7.35, 0.32, 0.12), TIMBER)
    add("plate_l", xs[0], 0.0, beam_top + 6.0, yaw, (3.35, 0.32, 0.12), TIMBER)
    add("plate_r", xs[-1], 0.0, beam_top + 6.0, yaw, (3.35, 0.32, 0.12), TIMBER)

    def dougong(tag, x, y, outward):
        z = plate_top
        add(tag + "_dou", x, y, z + 8.0, ident, (0.36, 0.36, 0.16), TIMBER)
        add(tag + "_gong", x, y, z + 20.0, ident, (0.86, 0.16, 0.13), TIMBER)
        add(tag + "_qiao", x, y + outward * 24.0, z + 22.0, ident, (0.15, 0.72, 0.13), TIMBER)
        add(tag + "_ling", x, y + outward * 46.0, z + 34.0, ident, (0.66, 0.14, 0.12), TIMBER)
        add(tag + "_qiao2", x, y + outward * 30.0, z + 38.0, ident, (0.13, 0.58, 0.11), TIMBER)

    for ix, x in enumerate(xs):
        dougong("df_%d" % ix, x, front_y, 1.0)
        dougong("db_%d" % ix, x, back_y, -1.0)
    for index in range(3):
        mid = (xs[index] + xs[index + 1]) * 0.5
        dougong("bf_%d" % index, mid, front_y, 1.0)
        dougong("bb_%d" % index, mid, back_y, -1.0)
    for x, side, tag in ((xs[0], -1.0, "l"), (xs[-1], 1.0, "r")):
        for y, row in ((front_y, "f"), (back_y, "b")):
            add(
                "sideqiao_%s%s" % (tag, row),
                x + side * 28.0,
                y,
                plate_top + 24.0,
                yaw,
                (0.62, 0.15, 0.13),
                TIMBER,
            )

    slope = math.hypot(eave_y, rise)
    for index in range(9):
        sample = (index + 0.5) / 9.0
        y = eave_y * sample
        z = ridge_z - rise * sample
        length = 7.7 - 1.15 * sample
        add("tile_f_%d" % index, 0.0, y, z, front_q, (length, 0.48, 0.07), TILE)
        add("tile_b_%d" % index, 0.0, -y, z, back_q, (length, 0.48, 0.07), TILE)
    for side in (-1.0, 1.0):
        add("barge_f_%d" % int(side), side * 398.0, eave_y * 0.5, ridge_z - rise * 0.5, front_q, (0.07, slope / 100.0, 0.32), TIMBER)
        add("barge_b_%d" % int(side), side * 398.0, -eave_y * 0.5, ridge_z - rise * 0.5, back_q, (0.07, slope / 100.0, 0.32), TIMBER)
        add("gable_%d" % int(side), side * 352.0, 0.0, ridge_z - 70.0, ident, (0.14, 0.85, 1.15), RED)
        add("fish_%d" % int(side), side * 398.0, 0.0, ridge_z - 55.0, ident, (0.08, 0.36, 0.62), TIMBER)
        add("chiwen_%d" % int(side), side * 330.0, 0.0, ridge_z + 28.0, ident, (0.34, 0.28, 0.58), TIMBER)
        add("curl_%d" % int(side), side * 352.0, 0.0, ridge_z + 52.0, ident, (0.18, 0.16, 0.22), TIMBER)
    add("ridge", 0.0, 0.0, ridge_z + 8.0, ident, (6.4, 0.30, 0.22), TILE)
    for index in range(13):
        x = -360.0 + index * 60.0
        add("drip_f_%d" % index, x, eave_y + 8.0, eave_z - 8.0, ident, (0.16, 0.18, 0.20), TILE)
        add("drip_b_%d" % index, x, -(eave_y + 8.0), eave_z - 8.0, ident, (0.16, 0.18, 0.20), TILE)
    for sx_sign in (-1.0, 1.0):
        for sy_sign in (-1.0, 1.0):
            add(
                "upturn_%d_%d" % (int(sx_sign), int(sy_sign)),
                sx_sign * 375.0,
                sy_sign * (eave_y + 6.0),
                eave_z + 28.0,
                _pitch(0.72 * sy_sign),
                (0.55, 0.70, 0.10),
                TIMBER,
            )

    add("wall_l", xs[0], 0.0, plat + col_h * 0.48, yaw, (2.85, 0.16, col_h / 100.0 * 0.90), RED)
    add("wall_r", xs[-1], 0.0, plat + col_h * 0.48, yaw, (2.85, 0.16, col_h / 100.0 * 0.90), RED)
    add("wall_back", 0.0, back_y - 12.0, plat + col_h * 0.48, ident, (6.7, 0.16, col_h / 100.0 * 0.90), RED)

    def lattice(tag, x, y, z, width_cm, height_cm, muntins):
        add(tag + "_paper", x, y - 4.0, z, ident, (width_cm / 100.0, 0.03, height_cm / 100.0), PAPER)
        add(tag + "_railT", x, y, z + height_cm * 0.5 - 4.0, ident, (width_cm / 100.0, 0.08, 0.08), LATTICE)
        add(tag + "_railB", x, y, z - height_cm * 0.5 + 4.0, ident, (width_cm / 100.0, 0.08, 0.08), LATTICE)
        add(tag + "_railM", x, y, z, ident, (width_cm / 100.0, 0.06, 0.06), LATTICE)
        add(tag + "_postL", x - width_cm * 0.5 + 4.0, y, z, ident, (0.08, 0.08, height_cm / 100.0), LATTICE)
        add(tag + "_postR", x + width_cm * 0.5 - 4.0, y, z, ident, (0.08, 0.08, height_cm / 100.0), LATTICE)
        gap = width_cm / float(muntins + 1)
        for index in range(muntins):
            add(
                "%s_munt_%d" % (tag, index),
                x - width_cm * 0.5 + gap * (index + 1),
                y,
                z,
                ident,
                (0.045, 0.05, height_cm / 100.0 * 0.92),
                LATTICE,
            )

    lattice("door", 0.0, front_y + 20.0, plat + 155.0, 168.0, 290.0, 5)
    for row in range(5):
        for col in range(4):
            add(
                "stud_%d_%d" % (row, col),
                -54.0 + col * 36.0,
                front_y + 26.0,
                plat + 55.0 + row * 48.0,
                ident,
                (0.07, 0.04, 0.07),
                TIMBER,
            )
    add("plaque", 0.0, front_y + 24.0, col_top - 8.0, ident, (1.85, 0.08, 0.48), TIMBER)
    for side, x in enumerate((-bay, bay)):
        add(
            "sill_%d" % side,
            x,
            front_y + 16.0,
            plat + 48.0,
            ident,
            (1.55, 0.18, 0.96),
            RED,
        )
        lattice("win_%d" % side, x, front_y + 22.0, plat + 175.0, 140.0, 145.0, 4)

    return parts, outward


def _write_csv(parts):
    os.makedirs(os.path.dirname(CSV_PATH), exist_ok=True)
    with open(CSV_PATH, "w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(COLUMNS)
        for name, rot, loc, scale, kind in parts:
            writer.writerow(
                (
                    name,
                    (
                        "(Rotation=(X=%.7f,Y=%.7f,Z=%.7f,W=%.7f),"
                        "Translation=(X=%.3f,Y=%.3f,Z=%.3f),"
                        "Scale3D=(X=%.5f,Y=%.5f,Z=%.5f))"
                        % (rot[0], rot[1], rot[2], rot[3], loc[0], loc[1], loc[2], scale[0], scale[1], scale[2])
                    ),
                    "1.0",
                    "(X=-1.000000,Y=-1.000000,Z=-1.000000)",
                    "(X=1.000000,Y=1.000000,Z=1.000000)",
                    "(X=1.000000,Y=1.000000,Z=1.000000,W=1.000000)",
                    "0.5",
                    str(int(kind)),
                    "-1",
                )
            )
    _log("csv rows %d" % len(parts))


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
    task.set_editor_property("destination_name", "DT_ShushanUnitExtrusion")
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
        raise RuntimeError("chinese hall table import failed")
    unreal.EditorAssetLibrary.save_loaded_asset(table)
    _log("table rows %d" % _row_count(table))
    return table


def _add_node(graph, settings_class):
    result = graph.add_node_of_type(settings_class)
    if isinstance(result, tuple):
        return result[0], result[1] if len(result) > 1 else None
    return result, None


def _surface(asset_name, path, color, roughness):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.EditorAssetLibrary.load_asset(path)
        if material is not None:
            return material
    unreal.EditorAssetLibrary.make_directory(ASSET_DIR)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        asset_name, ASSET_DIR, unreal.Material, unreal.MaterialFactoryNew()
    )
    try:
        material.set_editor_property("two_sided", True)
    except Exception:
        pass
    library = unreal.MaterialEditingLibrary
    base = library.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -320, -40)
    base.set_editor_property("constant", unreal.LinearColor(color[0], color[1], color[2], 1.0))
    library.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = library.create_material_expression(material, unreal.MaterialExpressionConstant, -320, 160)
    rough.set_editor_property("r", roughness)
    library.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    library.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    return material


def _mesh_entry(material):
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
    return entry


def _attribute_input(name):
    helpers = unreal.PCGAttributePropertySelectorBlueprintHelpers
    base = helpers.set_attribute_name(unreal.PCGAttributePropertyInputSelector(), unreal.Name(name))
    selector = unreal.PCGAttributePropertyInputSelector()
    selector.import_text(base.export_text())
    return selector


def _set_any(obj, names, value):
    last = None
    for name in names:
        try:
            obj.set_editor_property(name, value)
            return name
        except Exception as exc:
            last = exc
    raise RuntimeError("%s: %s" % (names, last))


def _build_graph(table, materials):
    if unreal.EditorAssetLibrary.does_asset_exist(GRAPH_PATH):
        unreal.EditorAssetLibrary.delete_asset(GRAPH_PATH)
    graph = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "PCG_ShushanUnitExtrusion", ASSET_DIR, unreal.PCGGraph, unreal.PCGGraphFactory()
    )
    source, source_settings = _add_node(graph, unreal.PCGLoadDataTableSettings)
    source_settings.set_editor_property("data_table", table)
    transfer, transfer_settings = _add_node(graph, unreal.PCGAttributeTransferSettings)
    helpers = unreal.PCGAttributePropertySelectorBlueprintHelpers
    source_base = helpers.set_attribute_name(unreal.PCGAttributePropertyInputSelector(), unreal.Name("Transform"))
    source_selector = unreal.PCGAttributePropertyInputSelector()
    source_selector.import_text(source_base.export_text())
    target_base = helpers.set_point_property(
        unreal.PCGAttributePropertyOutputSelector(), unreal.PCGPointProperties.TRANSFORM
    )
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
        filter_settings.set_editor_property("target_attribute", _attribute_input("Seed"))
        _set_any(filter_settings, ("use_constant_threshold", "b_use_constant_threshold"), True)
        constant = unreal.PCGMetadataTypesConstantStruct()
        constant.set_editor_property("type", unreal.PCGMetadataTypes.INTEGER32)
        constant.set_editor_property("int32_value", int(seed))
        filter_settings.set_editor_property("attribute_types", constant)
        graph.add_edge(transfer, "Out", point_filter, "In")
        spawner, spawner_settings = _add_node(graph, unreal.PCGStaticMeshSpawnerSettings)
        spawner_settings.set_mesh_selector_type(unreal.PCGMeshSelectorWeighted)
        selector = spawner_settings.get_editor_property("mesh_selector_parameters")
        selector.set_editor_property("mesh_entries", [_mesh_entry(material)])
        graph.add_edge(point_filter, "InsideFilter", spawner, "In")
        graph.add_edge(spawner, "Out", output, "Out")
    unreal.EditorAssetLibrary.save_loaded_asset(graph)
    _log("graph saved")
    return graph


def _try_set(obj, name, value):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception:
        return False


def _spawn_volume(graph, origin):
    existing = _find(VOLUME_LABEL)
    rotation = unreal.Rotator()
    rotation.pitch = 0.0
    rotation.yaw = 0.0
    rotation.roll = 0.0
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
    if not _try_set(component, "is_component_partitioned", False):
        _try_set(component, "b_is_component_partitioned", False)
    if not _try_set(component, "activated", True):
        _try_set(component, "b_activated", True)
    component.set_graph(graph)
    _try_set(component, "generation_trigger", unreal.PCGComponentGenerationTrigger.GENERATE_ON_DEMAND)
    component.generate_local(True)
    _log("generation requested")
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


def _near_host(actor, origin):
    for comp in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
        if int(comp.get_instance_count()) <= 0:
            continue
        result = comp.get_instance_transform(0, True)
        xform = result[1] if isinstance(result, tuple) else result
        loc = xform.translation
        return abs(loc.x - origin[0]) + abs(loc.y - origin[1]) + abs(loc.z - origin[2]) < 1200.0
    return False


def _hide_solid():
    host = _find(ACTOR_LABEL)
    if host is None:
        return
    try:
        host.static_mesh_component.set_static_mesh(None)
    except Exception as exc:
        _warn("clear mesh skipped %s" % exc)
    try:
        host.static_mesh_component.set_visibility(False)
    except Exception:
        pass


def _frame(origin):
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    ox = float(getattr(unreal, "_shushan_unit_pcg_ox", 0.0))
    oy = float(getattr(unreal, "_shushan_unit_pcg_oy", 1.0))
    oz = float(getattr(unreal, "_shushan_unit_pcg_oz", 0.0))
    length = math.sqrt(ox * ox + oy * oy + oz * oz) or 1.0
    ox, oy, oz = ox / length, oy / length, oz / length
    target = unreal.Vector(
        float(getattr(unreal, "_shushan_unit_pcg_tx", origin[0])),
        float(getattr(unreal, "_shushan_unit_pcg_ty", origin[1])),
        float(getattr(unreal, "_shushan_unit_pcg_tz", origin[2] + 120.0)),
    )
    distance = float(getattr(unreal, "_shushan_unit_pcg_dist", 2200.0))
    camera = unreal.Vector(target.x + ox * distance, target.y + oy * distance, target.z + distance * 0.22)
    editor.set_level_viewport_camera_info(camera, unreal.MathLibrary.find_look_at_rotation(camera, target))


def _unregister():
    handle = getattr(unreal, "_shushan_unit_pcg_handle", None)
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
    unreal._shushan_unit_pcg_handle = None


def _on_tick(_delta_time):
    actor = getattr(unreal, "_shushan_unit_pcg_actor", None)
    started = getattr(unreal, "_shushan_unit_pcg_started", None)
    expected = getattr(unreal, "_shushan_unit_pcg_expected", 0)
    if actor is None or started is None:
        return
    frame = getattr(unreal, "_shushan_unit_pcg_frame", 0) + 1
    unreal._shushan_unit_pcg_frame = frame
    if frame % 8 != 0:
        return
    try:
        count = _instance_count(actor)
    except Exception as exc:
        _log("FAILED count %s" % exc)
        _unregister()
        return
    origin = getattr(unreal, "_shushan_unit_pcg_origin", (0.0, 0.0, 0.0))
    if count == expected and expected > 0 and _near_host(actor, origin):
        try:
            for comp in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
                try:
                    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                except Exception:
                    pass
                try:
                    comp.set_cast_shadow(False)
                except Exception:
                    pass
            component = actor.get_editor_property("pcg_component")
            if not _try_set(component, "regenerate_in_editor", False):
                _try_set(component, "b_regenerate_in_editor", False)
            _hide_solid()
            try:
                _frame(origin)
            except Exception as exc:
                _warn("frame skipped %s" % exc)
            unreal.EditorLevelLibrary.save_current_level()
            _log("READY parts %d chinese-hall" % count)
        except Exception as exc:
            _log("FAILED finish %s\n%s" % (exc, traceback.format_exc()))
        _unregister()
        return
    if time.time() - started > 40.0:
        _log("FAILED instances %d expected %d near %s" % (count, expected, _near_host(actor, origin)))
        _unregister()


def _arm(actor, expected, origin, outward):
    unreal._shushan_unit_pcg_actor = actor
    unreal._shushan_unit_pcg_started = time.time()
    unreal._shushan_unit_pcg_expected = expected
    unreal._shushan_unit_pcg_origin = origin
    unreal._shushan_unit_pcg_ox = float(outward[0])
    unreal._shushan_unit_pcg_oy = float(outward[1])
    unreal._shushan_unit_pcg_oz = float(outward[2])
    unreal._shushan_unit_pcg_frame = 0
    register = getattr(unreal, "register_slate_post_tick_callback", None)
    if register is None:
        import _unreal_slate

        register = _unreal_slate.register_slate_post_tick_callback
    unreal._shushan_unit_pcg_handle = register(_on_tick)


def setup():
    host = _find(ACTOR_LABEL)
    if host is None:
        raise RuntimeError("missing " + ACTOR_LABEL)
    xform = host.get_actor_transform()
    origin = (xform.translation.x, xform.translation.y, xform.translation.z)
    rotation = xform.rotation
    quat = _qnorm((rotation.x, rotation.y, rotation.z, rotation.w))
    parts, outward = _hall(origin, quat, "hall", 1.0, 0.0)
    half = 450.0
    gap = 420.0
    cursor = half + gap
    sizes = (0.46, 0.68, 0.86, 1.42, 2.05)
    for index, size in enumerate(sizes):
        center = cursor + half * size
        extra, _ignored = _hall(origin, quat, "b%d" % (index + 1), size, center)
        parts.extend(extra)
        cursor = center + half * size + gap
    right = _qrot(quat, (1.0, 0.0, 0.0))
    mid = (cursor - gap - half * sizes[-1]) * 0.5
    unreal._shushan_unit_pcg_tx = origin[0] + right[0] * mid
    unreal._shushan_unit_pcg_ty = origin[1] + right[1] * mid
    unreal._shushan_unit_pcg_tz = origin[2] + 80.0
    unreal._shushan_unit_pcg_dist = max(3200.0, cursor * 0.72)
    _hide_solid()
    _log("host %.0f %.0f %.0f halls 6 parts %d" % (origin[0], origin[1], origin[2], len(parts)))
    _write_csv(parts)
    table = _import_table()
    materials = (
        (RED, _surface("M_CnRed", RED_PATH, (0.58, 0.06, 0.04), 0.72)),
        (STONE, _surface("M_CnStone", STONE_PATH, (0.62, 0.60, 0.55), 0.9)),
        (TILE, _surface("M_CnTile", TILE_PATH, (0.16, 0.22, 0.20), 0.65)),
        (TIMBER, _surface("M_CnTimber", TIMBER_PATH, (0.66, 0.44, 0.18), 0.55)),
        (LATTICE, _surface("M_CnLattice", LATTICE_PATH, (0.14, 0.07, 0.04), 0.6)),
        (PAPER, _surface("M_CnPaper", PAPER_PATH, (0.88, 0.84, 0.74), 0.85)),
    )
    graph = _build_graph(table, materials)
    volume = _spawn_volume(graph, origin)
    _arm(volume, len(parts), origin, outward)
    _log("generating %d" % len(parts))


setup()
