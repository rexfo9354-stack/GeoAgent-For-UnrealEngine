# -*- coding: utf-8 -*-
"""Build a PCG graph for the Shushan building boxes and generate it.

Load Data Table reads one PCG point row per footprint. The Transform column is
mapped to the point transform. Seed is the 2 km chunk id and stays a metadata
attribute, so Attribute Partition can emit one point set per cell. The Static
Mesh Spawner then instances the engine cube once per cell on a single PCG volume.
"""
import os
import time
import traceback

import unreal

JSON_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\buildings_rows.csv"
STATUS_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\pcg_status.txt"
ASSET_DIR = "/Game/PCG/ShushanBuildings"
TABLE_PATH = ASSET_DIR + "/DT_ShushanBuildings"
GRAPH_PATH = ASSET_DIR + "/PCG_ShushanBuildings"
CHUNK_GRAPH_PATH = ASSET_DIR + "/PCG_ShushanBuildingsChunks"
BIN_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\buildings_points.bin"
MATERIAL_PATH = ASSET_DIR + "/M_ShushanBuilding"
CUBE_PATH = "/Engine/BasicShapes/Cube"
VOLUME_LABEL = "ShushanBuildingPCG"


def _log(text):
    unreal.log("SHUSHAN_PCG " + text)


def _warn(text):
    unreal.log_warning("SHUSHAN_PCG " + text)


def _status(text):
    _log(text)
    try:
        with open(STATUS_PATH, "w", encoding="utf-8") as handle:
            handle.write(text + "\n")
    except Exception:
        pass


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _add_node(graph, settings_class):
    result = graph.add_node_of_type(settings_class)
    if isinstance(result, tuple):
        node = result[0]
        settings = result[1] if len(result) > 1 else None
        return node, settings
    return result, None


def _row_count(table):
    library = unreal.DataTableFunctionLibrary
    if hasattr(library, "get_data_table_row_names"):
        return len(library.get_data_table_row_names(table))
    return -1


def _try_set(obj, name, value):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as exc:
        _warn("%s skipped: %s" % (name, exc))
        return False


def ensure_table():
    if unreal.EditorAssetLibrary.does_asset_exist(TABLE_PATH):
        existing = unreal.EditorAssetLibrary.load_asset(TABLE_PATH)
        if existing is not None and _row_count(existing) >= 60000:
            _log("table reused %d" % _row_count(existing))
            return existing
        unreal.EditorAssetLibrary.delete_asset(TABLE_PATH)
    unreal.EditorAssetLibrary.make_directory(ASSET_DIR)
    row_struct = unreal.PCGPoint.static_struct()
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", JSON_PATH)
    task.set_editor_property("destination_path", ASSET_DIR)
    task.set_editor_property("destination_name", "DT_ShushanBuildings")
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    factory = unreal.CSVImportFactory()
    settings = factory.get_editor_property("automated_import_settings")
    settings.set_editor_property("import_row_struct", row_struct)
    settings.set_editor_property("import_type", unreal.CSVImportType.ECSV_DATA_TABLE)
    factory.set_editor_property("automated_import_settings", settings)
    task.set_editor_property("factory", factory)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    table = unreal.EditorAssetLibrary.load_asset(TABLE_PATH)
    if table is None:
        paths = task.get_editor_property("imported_object_paths")
        raise RuntimeError("data table import produced no asset %s" % (paths,))
    count = _row_count(table)
    _log("table rows %d" % count)
    if count == 0:
        raise RuntimeError("data table imported zero rows")
    unreal.EditorAssetLibrary.save_loaded_asset(table)
    return table


def _transform_selector():
    selector = unreal.PCGAttributePropertyInputSelector()
    selector.set_editor_property("selection", unreal.PCGAttributePropertySelection.POINT_PROPERTY)
    selector.set_editor_property("point_property", unreal.PCGPointProperties.TRANSFORM)
    helpers = unreal.PCGAttributePropertySelectorBlueprintHelpers
    changed = helpers.set_point_property(selector, unreal.PCGPointProperties.TRANSFORM)
    _log(
        "transform selector changed %s selection %s property %s name %s"
        % (
            changed,
            selector.get_editor_property("selection"),
            selector.get_editor_property("point_property"),
            helpers.get_name(selector),
        )
    )
    return selector


def _mesh_entry():
    mesh = unreal.EditorAssetLibrary.load_asset(CUBE_PATH)
    descriptor = unreal.SoftISMComponentDescriptor()
    descriptor.set_editor_property("static_mesh", mesh)
    if unreal.EditorAssetLibrary.does_asset_exist(MATERIAL_PATH):
        material = unreal.EditorAssetLibrary.load_asset(MATERIAL_PATH)
        try:
            descriptor.set_editor_property("override_materials", [material])
        except Exception as exc:
            _warn("material override skipped: %s" % exc)
    try:
        descriptor.set_editor_property("cast_shadow", False)
    except Exception as exc:
        _warn("cast shadow skipped: %s" % exc)
    entry = unreal.PCGMeshSelectorWeightedEntry()
    entry.set_editor_property("descriptor", descriptor)
    entry.set_editor_property("weight", 1)
    return entry


def _chunk_ids():
    import math
    import struct

    with open(BIN_PATH, "rb") as handle:
        magic, version, count = struct.unpack("<4sII", handle.read(12))
        raw = handle.read(count * 40)
    if magic != b"SHPC" or version != 1:
        raise RuntimeError("bad point file")
    cells = set()
    for index in range(count):
        px, py = struct.unpack_from("<2f", raw, index * 40)
        ix = int(math.floor((px / 100.0) / 2000.0))
        iy = int(math.floor((py / 100.0) / 2000.0))
        cells.add((ix + 64) * 1000 + (iy + 64))
    return sorted(cells)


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


def ensure_graph(table):
    if unreal.EditorAssetLibrary.does_asset_exist(CHUNK_GRAPH_PATH):
        unreal.EditorAssetLibrary.delete_asset(CHUNK_GRAPH_PATH)
    graph = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "PCG_ShushanBuildingsChunks", ASSET_DIR, unreal.PCGGraph, unreal.PCGGraphFactory()
    )
    source, source_settings = _add_node(graph, unreal.PCGLoadDataTableSettings)
    if source_settings is None:
        raise RuntimeError("load data table node has no settings")
    source_settings.set_editor_property("data_table", table)

    transfer, transfer_settings = _add_node(graph, unreal.PCGAttributeTransferSettings)
    helpers = unreal.PCGAttributePropertySelectorBlueprintHelpers
    source_base = helpers.set_attribute_name(
        unreal.PCGAttributePropertyInputSelector(), unreal.Name("Transform")
    )
    source_selector = unreal.PCGAttributePropertyInputSelector()
    source_selector.import_text(source_base.export_text())
    target_base = helpers.set_point_property(
        unreal.PCGAttributePropertyOutputSelector(), unreal.PCGPointProperties.TRANSFORM
    )
    target_selector = unreal.PCGAttributePropertyOutputSelector()
    target_selector.import_text(target_base.export_text())
    transfer_settings.set_editor_property("source_attribute_property", source_selector)
    transfer_settings.set_editor_property("target_attribute_property", target_selector)
    stored_target = transfer_settings.get_editor_property("target_attribute_property")
    stored_name = helpers.get_name(stored_target)
    stored_selection = helpers.get_selection(stored_target)
    _log("transfer target %s %s" % (stored_selection, stored_name))
    if str(stored_name) not in ("Transform", "$Transform") or "POINT" not in str(stored_selection).upper():
        raise RuntimeError("transfer target was not stored: %s %s" % (stored_selection, stored_name))

    rename, rename_settings = _add_node(graph, unreal.PCGMetadataRenameSettings)
    rename_settings.set_editor_property("attribute_to_rename", unreal.Name("Seed"))
    rename_settings.set_editor_property("new_attribute_name", unreal.Name("ChunkId"))

    output = graph.get_output_node()
    graph.remove_edge(graph.get_input_node(), "Out", output, "Out")
    graph.add_edge(source, "Out", transfer, "Source")
    graph.add_edge(source, "Out", transfer, "Target")
    graph.add_edge(transfer, "Out", rename, "In")
    chunk_target = _attribute_input("ChunkId")
    mesh_entry = _mesh_entry()
    for cell in _chunk_ids():
        point_filter, filter_settings = _add_node(graph, unreal.PCGPointFilterSettings)
        filter_settings.set_editor_property("operator", unreal.PCGPointFilterOperator.EQUAL)
        filter_settings.set_editor_property("target_attribute", chunk_target)
        _set_any(filter_settings, ("use_constant_threshold", "b_use_constant_threshold"), True)
        constant = unreal.PCGMetadataTypesConstantStruct()
        constant.set_editor_property("type", unreal.PCGMetadataTypes.INTEGER32)
        constant.set_editor_property("int32_value", int(cell))
        filter_settings.set_editor_property("attribute_types", constant)
        spawner, spawner_settings = _add_node(graph, unreal.PCGStaticMeshSpawnerSettings)
        spawner_settings.set_mesh_selector_type(unreal.PCGMeshSelectorWeighted)
        selector = spawner_settings.get_editor_property("mesh_selector_parameters")
        selector.set_editor_property("mesh_entries", [mesh_entry])
        graph.add_edge(rename, "Out", point_filter, "In")
        graph.add_edge(point_filter, "InsideFilter", spawner, "In")
        graph.add_edge(spawner, "Out", output, "Out")
    _log("chunk spawners %d" % len(_chunk_ids()))
    unreal.EditorAssetLibrary.save_loaded_asset(graph)
    _log("graph saved")
    return graph


def _component_stats(actor):
    seen = set()
    counts = []
    for comp in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
        path = comp.get_path_name()
        if path in seen:
            continue
        seen.add(path)
        counts.append(int(comp.get_instance_count()))
    if not counts:
        return 0, 0, 0
    return len(counts), sum(counts), max(counts)


def _count_instances(actor):
    return _component_stats(actor)[1]


def _has_world_offset(actor):
    for comp in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
        count = int(comp.get_instance_count())
        if count <= 0:
            continue
        for index in (0, count // 2, count - 1):
            result = comp.get_instance_transform(index, True)
            xform = result[1] if isinstance(result, tuple) else result
            loc = xform.translation
            if abs(loc.x) + abs(loc.y) > 10000.0:
                return True
    return False


def _finish_components(actor):
    material = None
    if unreal.EditorAssetLibrary.does_asset_exist(MATERIAL_PATH):
        material = unreal.EditorAssetLibrary.load_asset(MATERIAL_PATH)
    seen = set()
    for comp in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
        path = comp.get_path_name()
        if path in seen:
            continue
        seen.add(path)
        try:
            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        except Exception:
            pass
        try:
            comp.set_cast_shadow(False)
        except Exception:
            pass
        if material:
            try:
                comp.set_material(0, material)
            except Exception:
                pass


def spawn_volume(graph):
    actors = _actors()
    existing = None
    for actor in actors.get_all_level_actors():
        if actor.get_actor_label() == VOLUME_LABEL and actor.get_class().get_name() == "PCGVolume":
            existing = actor
            break
    if existing is None:
        rotation = unreal.Rotator()
        rotation.pitch = 0.0
        rotation.yaw = 0.0
        rotation.roll = 0.0
        existing = actors.spawn_actor_from_class(
            unreal.PCGVolume, unreal.Vector(0.0, 0.0, 0.0), rotation
        )
        existing.set_actor_label(VOLUME_LABEL)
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
    _try_set(
        component,
        "generation_trigger",
        unreal.PCGComponentGenerationTrigger.GENERATE_ON_DEMAND,
    )
    component.generate_local(True)
    _log("generation requested")
    return existing


def _remove_manual(pcg_actor):
    actors = _actors()
    removed = 0
    for actor in list(actors.get_all_level_actors()):
        if actor == pcg_actor:
            continue
        if actor.get_actor_label() != VOLUME_LABEL:
            continue
        if actor.get_class().get_name() == "PCGVolume":
            continue
        count = _count_instances(actor)
        actors.destroy_actor(actor)
        removed += count
    if removed:
        _log("removed manual instances %d" % removed)


def _watch(actor, started):
    count = _count_instances(actor)
    age = time.time() - started
    previous = getattr(unreal, "_shushan_pcg_watch_count", -1)
    stable = getattr(unreal, "_shushan_pcg_watch_stable", 0)
    if count == previous and count > 1000:
        stable += 1
    else:
        stable = 0
    unreal._shushan_pcg_watch_count = count
    unreal._shushan_pcg_watch_stable = stable
    if count > 90000:
        return count, True
    if count > 1000 and stable >= 15:
        return count, True
    if age > 240.0 and count == previous:
        return count, True
    return count, False


def _unregister():
    handle = getattr(unreal, "_shushan_pcg_graph_handle", None)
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
    unreal._shushan_pcg_graph_handle = None


def _on_tick(_delta_time):
    actor = getattr(unreal, "_shushan_pcg_actor", None)
    started = getattr(unreal, "_shushan_pcg_started", None)
    if actor is None or started is None:
        return
    frame = getattr(unreal, "_shushan_pcg_frame", 0) + 1
    unreal._shushan_pcg_frame = frame
    if frame % 20 != 0:
        return
    try:
        count, done = _watch(actor, started)
    except Exception as exc:
        _status("FAILED watch %s" % exc)
        _unregister()
        return
    if not done:
        if frame % 200 == 0:
            _log("waiting instances %d" % count)
        return
    try:
        components, total, largest = _component_stats(actor)
        offset_ok = _has_world_offset(actor)
        chunked_ok = (
            50000 <= total <= 90000
            and components >= 10
            and largest < 8000
            and offset_ok
        )
        restored = getattr(unreal, "_shushan_pcg_restored", False)
        if chunked_ok or (restored and total > 50000 and offset_ok):
            _finish_components(actor)
            component = actor.get_editor_property("pcg_component")
            if not _try_set(component, "regenerate_in_editor", False):
                _try_set(component, "b_regenerate_in_editor", False)
            _remove_manual(actor)
            try:
                unreal.EditorLoadingAndSavingUtils.save_current_level()
            except Exception as exc:
                _warn("level save failed: %s" % exc)
            label = "READY" if chunked_ok else "RESTORED"
            _status("%s %d components %d max %d" % (label, total, components, largest))
        elif not restored:
            fallback = unreal.EditorAssetLibrary.load_asset(GRAPH_PATH)
            component = actor.get_editor_property("pcg_component")
            component.set_graph(fallback)
            component.generate_local(True)
            unreal._shushan_pcg_restored = True
            unreal._shushan_pcg_started = time.time()
            unreal._shushan_pcg_watch_count = -1
            unreal._shushan_pcg_watch_stable = 0
            _log("chunk graph rejected %d components %d max %d; restoring" % (total, components, largest))
            return
        else:
            _status("FAILED instances %d components %d max %d" % (total, components, largest))
    except Exception as exc:
        _status("FAILED finish %s\n%s" % (exc, traceback.format_exc()))
    _unregister()


def _arm_watch(actor):
    unreal._shushan_pcg_restored = False
    unreal._shushan_pcg_actor = actor
    unreal._shushan_pcg_started = time.time()
    unreal._shushan_pcg_frame = 0
    unreal._shushan_pcg_watch_count = -1
    unreal._shushan_pcg_watch_stable = 0
    register = getattr(unreal, "register_slate_post_tick_callback", None)
    if register is None:
        import _unreal_slate

        register = _unreal_slate.register_slate_post_tick_callback
    unreal._shushan_pcg_graph_handle = register(_on_tick)


def setup():
    if not os.path.isfile(JSON_PATH):
        raise RuntimeError("missing " + JSON_PATH)
    _status("importing")
    table = ensure_table()
    graph = ensure_graph(table)
    actor = spawn_volume(graph)
    _arm_watch(actor)
    _status("generating")


if __name__ == "__main__":
    try:
        setup()
    except Exception as exc:
        _status("FAILED setup %s\n%s" % (exc, traceback.format_exc()))
