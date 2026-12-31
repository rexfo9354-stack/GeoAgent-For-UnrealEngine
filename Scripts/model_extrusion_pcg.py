# -*- coding: utf-8 -*-
"""Build the exterior facade of ShushanSmallestUnit_Extrusion with PCG.

The solid cube is removed. Walls sit on the outer faces of the box, with a
door and windows cut into the elevation and a dark panel set back in each
opening. Slabs stay inside that skin. Point seed 1 is the facade material
and seed 2 is the opening material.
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
WALL_PATH = ASSET_DIR + "/M_ShushanWall"
TRIM_PATH = ASSET_DIR + "/M_ShushanTrim"
GLASS_PATH = ASSET_DIR + "/M_ShushanGlass"
CUBE_PATH = "/Engine/BasicShapes/Cube"
CSV_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\extrusion_rows.csv"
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


def _parts(origin, quat, sx, sy, sz):
    stories = max(1, int(round(sz / 3.0)))
    if stories * 2.4 > sz:
        stories = max(1, int(sz / 2.4))
    story_cm = (sz * 100.0) / stories
    hx = sx * 50.0
    hy = sy * 50.0
    hz = sz * 50.0
    wall_t = 0.20
    slab_t = 0.16
    slab_cm = slab_t * 100.0
    wall_h = max(0.6, (story_cm - slab_cm) / 100.0)
    proud = 4.0
    half_t = wall_t * 50.0
    yaw90 = (0.0, 0.0, math.sin(math.pi / 4.0), math.cos(math.pi / 4.0))
    ident = (0.0, 0.0, 0.0, 1.0)
    parts = []
    used = set()

    def add(name, lx, ly, lz, local_quat, scale, kind):
        unique = name
        serial = 2
        while unique in used:
            unique = "%s_%d" % (name, serial)
            serial += 1
        used.add(unique)
        ox, oy, oz = _qrot(quat, (lx, ly, lz))
        parts.append(
            (
                unique,
                _qmul(quat, local_quat),
                (origin[0] + ox, origin[1] + oy, origin[2] + oz),
                scale,
                kind,
            )
        )

    def put(name, along_cm, face_cm, z_cm, scale, kind, along_x):
        if along_x:
            add(name, along_cm, face_cm, z_cm, ident, scale, kind)
        else:
            add(name, face_cm, along_cm, z_cm, yaw90, scale, kind)

    def face_at(sign, half_extent, extra):
        return sign * (half_extent + extra)

    def add_windows(tag, bottom, length, along_x, half_extent, sign, count, win_w):
        face = face_at(sign, half_extent, proud - half_t)
        trim = face_at(sign, half_extent, proud + 5.0)
        glass = face_at(sign, half_extent, proud - wall_t * 100.0 - 2.0)
        sill_h = min(0.58, wall_h * 0.22)
        header_h = min(0.30, wall_h * 0.12)
        mid_h = max(0.55, wall_h - sill_h - header_h)
        mid_z = bottom + sill_h * 100.0 + mid_h * 50.0
        margin = 0.30
        span = max(0.5, length - margin * 2.0)
        win_w = min(win_w, span / count - 0.16)
        bay = span / float(count)
        centers = [-span * 0.5 + bay * (index + 0.5) for index in range(count)]
        put(tag + "_sill", 0.0, face, bottom + sill_h * 50.0, (length, wall_t, sill_h), 1, along_x)
        put(
            tag + "_header",
            0.0,
            face,
            bottom + wall_h * 100.0 - header_h * 50.0,
            (length, wall_t, header_h),
            1,
            along_x,
        )
        intervals = [(-length * 0.5, length * 0.5)]
        for center in centers:
            left = center - win_w * 0.5
            right = center + win_w * 0.5
            nxt = []
            for lo, hi in intervals:
                if right <= lo or left >= hi:
                    nxt.append((lo, hi))
                    continue
                if left - lo > 0.04:
                    nxt.append((lo, left))
                if hi - right > 0.04:
                    nxt.append((right, hi))
            intervals = nxt
        for index, (lo, hi) in enumerate(intervals):
            put(
                "%s_pier_%d" % (tag, index),
                (lo + hi) * 50.0,
                face,
                mid_z,
                (hi - lo, wall_t, mid_h),
                1,
                along_x,
            )
        for index, center in enumerate(centers):
            along = center * 100.0
            put("%s_glass_%d" % (tag, index), along, glass, mid_z, (win_w * 0.9, 0.035, mid_h * 0.9), 2, along_x)
            put("%s_mullion_%d" % (tag, index), along, trim, mid_z, (0.045, 0.055, mid_h * 0.9), 3, along_x)
            frame_h = mid_h + 0.08
            jamb = (win_w * 0.5 + 0.04) * 100.0
            put("%s_jambL_%d" % (tag, index), along - jamb, trim, mid_z, (0.07, 0.07, frame_h), 3, along_x)
            put("%s_jambR_%d" % (tag, index), along + jamb, trim, mid_z, (0.07, 0.07, frame_h), 3, along_x)
            put(
                "%s_lintel_%d" % (tag, index),
                along,
                trim,
                mid_z + (mid_h * 0.5 + 0.045) * 100.0,
                (win_w + 0.16, 0.07, 0.07),
                3,
                along_x,
            )
            put(
                "%s_silllip_%d" % (tag, index),
                along,
                trim,
                mid_z - (mid_h * 0.5 + 0.04) * 100.0,
                (win_w + 0.24, 0.10, 0.06),
                3,
                along_x,
            )

    def add_door(tag, bottom, sign):
        face = face_at(sign, hy, proud - half_t)
        trim = face_at(sign, hy, proud + 5.0)
        glass = face_at(sign, hy, proud - wall_t * 100.0 - 2.0)
        door_w = min(0.92, sx * 0.24)
        transom_h = 0.36
        door_h = max(1.65, wall_h - transom_h - 0.26)
        head_h = max(0.14, wall_h - door_h - transom_h)
        pier = (sx - door_w) * 0.5
        shift = (door_w * 0.5 + pier * 0.5) * 100.0
        for side, side_sign in enumerate((-1.0, 1.0)):
            put(
                "%s_pier_%d" % (tag, side),
                side_sign * shift,
                face,
                bottom + wall_h * 50.0,
                (pier, wall_t, wall_h),
                1,
                True,
            )
            panel_w = min(0.58, pier * 0.55)
            panel_h = min(1.25, wall_h * 0.42)
            put(
                "%s_panel_%d" % (tag, side),
                side_sign * shift,
                trim,
                bottom + 70.0 + panel_h * 50.0,
                (panel_w, 0.045, panel_h),
                3,
                True,
            )
        put(tag + "_leaf", 0.0, glass, bottom + door_h * 50.0, (door_w * 0.88, 0.04, door_h * 0.96), 2, True)
        transom_z = bottom + door_h * 100.0 + transom_h * 50.0
        put(tag + "_transom", 0.0, glass, transom_z, (door_w * 0.88, 0.035, transom_h * 0.8), 2, True)
        put(
            tag + "_head",
            0.0,
            face,
            bottom + wall_h * 100.0 - head_h * 50.0,
            (door_w, wall_t, head_h),
            1,
            True,
        )
        frame_h = door_h + transom_h
        frame_z = bottom + frame_h * 50.0
        jamb = (door_w * 0.5 + 0.045) * 100.0
        put(tag + "_frameL", -jamb, trim, frame_z, (0.08, 0.07, frame_h), 3, True)
        put(tag + "_frameR", jamb, trim, frame_z, (0.08, 0.07, frame_h), 3, True)
        put(
            tag + "_frameT",
            0.0,
            trim,
            bottom + frame_h * 100.0 + 3.0,
            (door_w + 0.18, 0.07, 0.08),
            3,
            True,
        )
        canopy_d = 0.46
        put(
            tag + "_canopy",
            0.0,
            sign * (hy + proud + canopy_d * 50.0),
            bottom + door_h * 100.0 + 2.0,
            (door_w + 0.62, canopy_d, 0.07),
            3,
            True,
        )

    for index in range(stories + 1):
        if index == 0:
            center_z = -hz + slab_cm * 0.5
            scale = (sx, sy, slab_t)
        elif index == stories:
            center_z = hz - slab_cm * 0.5
            scale = (sx + 0.36, sy + 0.36, slab_t)
        else:
            center_z = -hz + index * story_cm
            scale = (max(0.4, sx - 0.08), max(0.4, sy - 0.08), slab_t)
        add("slab_%d" % index, 0.0, 0.0, center_z, ident, scale, 1)

    facing = _qrot(quat, (0.0, 1.0, 0.0))
    door_sign = 1.0 if facing[1] > 0.0 else -1.0
    outward = _qrot(quat, (0.0, door_sign, 0.0))
    long_windows = 2 if sx >= 3.1 else 1
    side_windows = 2 if sy >= 3.1 else 1

    for sign in (-1.0, 1.0):
        put(
            "plinth_x_%d" % int(sign),
            0.0,
            face_at(sign, hy, proud + 2.0),
            -hz + 19.0,
            (sx + 0.20, 0.12, 0.38),
            3,
            True,
        )
        put(
            "plinth_y_%d" % int(sign),
            0.0,
            face_at(sign, hx, proud + 2.0),
            -hz + 19.0,
            (sy + 0.20, 0.12, 0.38),
            3,
            False,
        )
    for level in range(1, stories + 1):
        band_z = -hz + level * story_cm
        if level == stories:
            band_z = hz - slab_cm - 8.0
        for sign in (-1.0, 1.0):
            put(
                "belt_x_%d_%d" % (level, int(sign)),
                0.0,
                face_at(sign, hy, proud + 4.0),
                band_z,
                (sx + 0.16, 0.08, 0.12),
                3,
                True,
            )
            put(
                "belt_y_%d_%d" % (level, int(sign)),
                0.0,
                face_at(sign, hx, proud + 4.0),
                band_z,
                (sy + 0.16, 0.08, 0.12),
                3,
                False,
            )
    pilaster_h = max(0.8, sz - 0.62)
    pilaster_z = -hz + 38.0 + pilaster_h * 50.0
    for x_sign in (-1.0, 1.0):
        for y_sign in (-1.0, 1.0):
            put(
                "pilaster_x_%d_%d" % (int(x_sign), int(y_sign)),
                x_sign * (hx - 12.0),
                face_at(y_sign, hy, proud + 5.0),
                pilaster_z,
                (0.16, 0.07, pilaster_h),
                3,
                True,
            )
            put(
                "pilaster_y_%d_%d" % (int(x_sign), int(y_sign)),
                y_sign * (hy - 12.0),
                face_at(x_sign, hx, proud + 5.0),
                pilaster_z,
                (0.16, 0.07, pilaster_h),
                3,
                False,
            )

    for story in range(stories):
        bottom = -hz + story * story_cm + (slab_cm if story == 0 else slab_cm * 0.5)
        for sign in (-1.0, 1.0):
            if story == 0 and sign == door_sign:
                add_door("entry", bottom, sign)
            else:
                add_windows(
                    "long_%d_%d" % (story, int(sign)),
                    bottom,
                    sx,
                    True,
                    hy,
                    sign,
                    long_windows,
                    0.92,
                )
            add_windows(
                "side_%d_%d" % (story, int(sign)),
                bottom,
                sy,
                False,
                hx,
                sign,
                side_windows,
                0.62,
            )
    return stories, parts, outward


def _write_csv(parts):
    os.makedirs(os.path.dirname(CSV_PATH), exist_ok=True)
    with open(CSV_PATH, "w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(COLUMNS)
        for name, quat, loc, scale, kind in parts:
            writer.writerow(
                (
                    name,
                    (
                        "(Rotation=(X=%.7f,Y=%.7f,Z=%.7f,W=%.7f),"
                        "Translation=(X=%.3f,Y=%.3f,Z=%.3f),"
                        "Scale3D=(X=%.5f,Y=%.5f,Z=%.5f))"
                        % (quat[0], quat[1], quat[2], quat[3], loc[0], loc[1], loc[2], scale[0], scale[1], scale[2])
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
        raise RuntimeError("extrusion table import failed")
    unreal.EditorAssetLibrary.save_loaded_asset(table)
    _log("table rows %d" % _row_count(table))
    return table


def _add_node(graph, settings_class):
    result = graph.add_node_of_type(settings_class)
    if isinstance(result, tuple):
        return result[0], result[1] if len(result) > 1 else None
    return result, None


def _surface(asset_name, path, color, emissive):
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
    if emissive is not None:
        glow = library.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -320, 120)
        glow.set_editor_property("constant", unreal.LinearColor(emissive[0], emissive[1], emissive[2], 1.0))
        library.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    rough = library.create_material_expression(material, unreal.MaterialExpressionConstant, -320, 280)
    rough.set_editor_property("r", 0.82 if emissive is None else 0.35)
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


def _seed_filter(graph, source_node, seed_value):
    point_filter, filter_settings = _add_node(graph, unreal.PCGPointFilterSettings)
    filter_settings.set_editor_property("operator", unreal.PCGPointFilterOperator.EQUAL)
    filter_settings.set_editor_property("target_attribute", _attribute_input("Seed"))
    _set_any(filter_settings, ("use_constant_threshold", "b_use_constant_threshold"), True)
    constant = unreal.PCGMetadataTypesConstantStruct()
    constant.set_editor_property("type", unreal.PCGMetadataTypes.INTEGER32)
    constant.set_editor_property("int32_value", int(seed_value))
    filter_settings.set_editor_property("attribute_types", constant)
    graph.add_edge(source_node, "Out", point_filter, "In")
    return point_filter


def _spawner(graph, material):
    spawner, spawner_settings = _add_node(graph, unreal.PCGStaticMeshSpawnerSettings)
    spawner_settings.set_mesh_selector_type(unreal.PCGMeshSelectorWeighted)
    selector = spawner_settings.get_editor_property("mesh_selector_parameters")
    selector.set_editor_property("mesh_entries", [_mesh_entry(material)])
    return spawner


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
        point_filter = _seed_filter(graph, transfer, seed)
        spawner = _spawner(graph, material)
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
    if existing is None or existing.get_class().get_name() != "PCGVolume":
        if existing is not None:
            _actors().destroy_actor(existing)
        rotation = unreal.Rotator()
        rotation.pitch = 0.0
        rotation.yaw = 0.0
        rotation.roll = 0.0
        existing = _actors().spawn_actor_from_class(
            unreal.PCGVolume, unreal.Vector(origin[0], origin[1], origin[2]), rotation
        )
        existing.set_actor_label(VOLUME_LABEL)
    else:
        existing.set_actor_location(unreal.Vector(origin[0], origin[1], origin[2]), False, False)
    existing.set_actor_scale3d(unreal.Vector(1.0, 1.0, 1.0))
    try:
        existing.set_folder_path("PCG")
    except Exception:
        pass
    existing.set_actor_enable_collision(False)
    try:
        existing.detach_from_actor(
            unreal.DetachmentRule.KEEP_WORLD,
            unreal.DetachmentRule.KEEP_WORLD,
            unreal.DetachmentRule.KEEP_WORLD,
        )
    except Exception:
        pass
    existing.set_actor_scale3d(unreal.Vector(1.0, 1.0, 1.0))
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
        count = int(comp.get_instance_count())
        if count <= 0:
            continue
        result = comp.get_instance_transform(0, True)
        xform = result[1] if isinstance(result, tuple) else result
        loc = xform.translation
        return abs(loc.x - origin[0]) + abs(loc.y - origin[1]) + abs(loc.z - origin[2]) < 800.0
    return False


def _hide_solid():
    host = _find(ACTOR_LABEL)
    if host is None:
        return
    component = host.static_mesh_component
    try:
        component.set_static_mesh(None)
    except Exception as exc:
        _warn("clear mesh skipped %s" % exc)
    try:
        component.set_visibility(False)
    except Exception as exc:
        _warn("hide solid skipped %s" % exc)
    _log("solid mesh cleared")


def _frame(origin):
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    outward = getattr(unreal, "_shushan_unit_pcg_outward", (0.0, 1.0, 0.0))
    ox, oy, oz = outward
    length = math.sqrt(ox * ox + oy * oy + oz * oz) or 1.0
    ox, oy, oz = ox / length, oy / length, oz / length
    target = unreal.Vector(origin[0], origin[1], origin[2] + 40.0)
    camera = unreal.Vector(origin[0] + ox * 1100.0, origin[1] + oy * 1100.0, origin[2] + 180.0)
    rotation = unreal.MathLibrary.find_look_at_rotation(camera, target)
    editor.set_level_viewport_camera_info(camera, rotation)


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
    age = time.time() - started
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
            _frame(origin)
            unreal.EditorLevelLibrary.save_current_level()
            _log("READY parts %d stories %d" % (count, getattr(unreal, "_shushan_unit_pcg_stories", 0)))
        except Exception as exc:
            _log("FAILED finish %s\n%s" % (exc, traceback.format_exc()))
        _unregister()
        return
    if age > 25.0:
        near = False
        try:
            near = _near_host(actor, origin)
        except Exception:
            pass
        _log("FAILED instances %d expected %d near %s" % (count, expected, near))
        _unregister()


def _arm(actor, expected, origin, stories):
    unreal._shushan_unit_pcg_actor = actor
    unreal._shushan_unit_pcg_started = time.time()
    unreal._shushan_unit_pcg_expected = expected
    unreal._shushan_unit_pcg_origin = origin
    unreal._shushan_unit_pcg_stories = stories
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
    scale = xform.scale3d
    sx, sy, sz = abs(scale.x), abs(scale.y), abs(scale.z)
    if sx > 50.0 or sy > 50.0 or sz > 50.0:
        sx, sy, sz = sx / 100.0, sy / 100.0, sz / 100.0
    stories, parts, outward = _parts(origin, quat, sx, sy, sz)
    unreal._shushan_unit_pcg_outward = outward
    _hide_solid()
    _log(
        "host %.0f %.0f %.0f size %.2f x %.2f x %.2f m stories %d parts %d"
        % (origin[0], origin[1], origin[2], sx, sy, sz, stories, len(parts))
    )
    _write_csv(parts)
    table = _import_table()
    wall = _surface("M_ShushanWall", WALL_PATH, (0.74, 0.55, 0.40), None)
    trim = _surface("M_ShushanTrim", TRIM_PATH, (0.94, 0.92, 0.86), None)
    glass = _surface("M_ShushanGlass", GLASS_PATH, (0.06, 0.10, 0.14), (0.03, 0.06, 0.08))
    graph = _build_graph(table, ((1, wall), (2, glass), (3, trim)))
    volume = _spawn_volume(graph, origin)
    _arm(volume, len(parts), origin, stories)
    _log("generating %d" % len(parts))


setup()
