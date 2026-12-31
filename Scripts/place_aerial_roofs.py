# -*- coding: utf-8 -*-
"""Place the 122 sampled roofs as a separate PCG group.

Each point is a thin plate on the existing white box. The city table and the
62600-building graph are left unchanged.
"""
import csv
import re
import time

import unreal

ASSET_DIR = "/Game/PCG/ShushanBuildings"
TABLE_PATH = ASSET_DIR + "/DT_ShushanAerialRoofs"
GRAPH_PATH = ASSET_DIR + "/PCG_ShushanAerialRoofs"
CSV_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\aerial_roof_rows.csv"
CUBE_PATH = "/Engine/BasicShapes/Cube"
VOLUME_LABEL = "ShushanAerialRoofPCG"
SURFACES = (
    (1, "M_AerialRoofRed", (210, 96, 48), 0.75),
    (2, "M_AerialRoofGray", (168, 168, 166), 0.85),
    (3, "M_AerialRoofDark", (70, 74, 80), 0.7),
)
_TRANSLATION = re.compile(
    r"Translation=\(X=([-+0-9.]+),Y=([-+0-9.]+),Z=([-+0-9.]+)\)"
)


def _log(text):
    unreal.log("SHUSHAN_ROOF " + text)


def _warn(text):
    unreal.log_warning("SHUSHAN_ROOF " + text)


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _linear(channel):
    value = channel / 255.0
    if value <= 0.04045:
        return value / 12.92
    return ((value + 0.055) / 1.055) ** 2.4


def _row_count(table):
    library = unreal.DataTableFunctionLibrary
    if hasattr(library, "get_data_table_row_names"):
        return len(library.get_data_table_row_names(table))
    return -1


def _centroid():
    xs, ys, zs = [], [], []
    with open(CSV_PATH, encoding="utf-8", newline="") as handle:
        for row in csv.DictReader(handle):
            found = _TRANSLATION.search(row["Transform"])
            if found is None:
                continue
            xs.append(float(found.group(1)))
            ys.append(float(found.group(2)))
            zs.append(float(found.group(3)))
    count = len(xs)
    if count <= 0:
        raise RuntimeError("roof csv is empty")
    return (sum(xs) / count, sum(ys) / count, sum(zs) / count), count


def _import_table():
    if unreal.EditorAssetLibrary.does_asset_exist(TABLE_PATH):
        unreal.EditorAssetLibrary.delete_asset(TABLE_PATH)
    unreal.EditorAssetLibrary.make_directory(ASSET_DIR)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", CSV_PATH)
    task.set_editor_property("destination_path", ASSET_DIR)
    task.set_editor_property("destination_name", "DT_ShushanAerialRoofs")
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
        raise RuntimeError("roof table import failed")
    unreal.EditorAssetLibrary.save_loaded_asset(table)
    return table


def _add_node(graph, settings_class):
    result = graph.add_node_of_type(settings_class)
    if isinstance(result, tuple):
        return result[0], result[1] if len(result) > 1 else None
    return result, None


def _surface(asset_name, color, roughness):
    path = ASSET_DIR + "/" + asset_name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        asset_name, ASSET_DIR, unreal.Material, unreal.MaterialFactoryNew()
    )
    try:
        material.set_editor_property("two_sided", True)
    except Exception:
        pass
    library = unreal.MaterialEditingLibrary
    base = library.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -300, 0)
    base.set_editor_property(
        "constant",
        unreal.LinearColor(_linear(color[0]), _linear(color[1]), _linear(color[2]), 1.0),
    )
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
        "PCG_ShushanAerialRoofs", ASSET_DIR, unreal.PCGGraph, unreal.PCGGraphFactory()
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
    mesh = unreal.EditorAssetLibrary.load_asset(CUBE_PATH)
    for seed, material in materials:
        point_filter, filter_settings = _add_node(graph, unreal.PCGPointFilterSettings)
        filter_settings.set_editor_property("operator", unreal.PCGPointFilterOperator.EQUAL)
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
        mesh_selector = spawner_settings.get_editor_property("mesh_selector_parameters")
        mesh_selector.set_editor_property("mesh_entries", [entry])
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


def _frame(origin):
    camera = unreal.Vector(origin[0], origin[1] - 28000.0, origin[2] + 42000.0)
    target = unreal.Vector(origin[0], origin[1], origin[2])
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    editor.set_level_viewport_camera_info(camera, unreal.MathLibrary.find_look_at_rotation(camera, target))


def _unregister():
    handle = getattr(unreal, "_shushan_roof_handle", None)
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
    unreal._shushan_roof_handle = None


def _on_tick(_delta):
    actor = getattr(unreal, "_shushan_roof_actor", None)
    started = getattr(unreal, "_shushan_roof_started", None)
    expected = getattr(unreal, "_shushan_roof_expected", 0)
    if actor is None or started is None:
        return
    frame = getattr(unreal, "_shushan_roof_frame", 0) + 1
    unreal._shushan_roof_frame = frame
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
            _frame(unreal._shushan_roof_origin)
            unreal.EditorLevelLibrary.save_current_level()
        except Exception as exc:
            _warn("finish %s" % exc)
        _log("READY parts %d" % count)
        _unregister()
        return
    if time.time() - started > 90.0:
        _log("FAILED instances %d expected %d" % (count, expected))
        _unregister()


def setup():
    origin, count = _centroid()
    _log("rows %d" % count)
    table = _import_table()
    materials = tuple(
        (seed, _surface(name, color, rough))
        for seed, name, color, rough in SURFACES
    )
    graph = _build_graph(table, materials)
    volume = _spawn_volume(graph, origin)
    unreal._shushan_roof_actor = volume
    unreal._shushan_roof_started = time.time()
    unreal._shushan_roof_expected = count
    unreal._shushan_roof_origin = origin
    unreal._shushan_roof_frame = 0
    register = getattr(unreal, "register_slate_post_tick_callback", None)
    if register is None:
        import _unreal_slate
        register = _unreal_slate.register_slate_post_tick_callback
    unreal._shushan_roof_handle = register(_on_tick)
    _log("generating %d" % count)


setup()
