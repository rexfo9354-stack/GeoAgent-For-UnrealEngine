# -*- coding: utf-8 -*-
"""Place Shushan Baidu buildings as instanced boxes in the Cesium scene.

UE 5.3 PCG cannot read shapefiles, and a Python subclass of the PCG blueprint
element cannot be generated in this editor. The point file from
shushan_buildings_to_pcg.py is the same input a Static Mesh Spawner would use:
one oriented box per footprint, scaled from the 100 cm engine cube.
"""
import os
import struct

import unreal

BIN_PATH = os.path.abspath(
    os.path.join(os.path.dirname(__file__), "..", "Data", "ShushanPCG", "buildings_points.bin")
)
ASSET_DIR = "/Game/PCG/ShushanBuildings"
MATERIAL_PATH = ASSET_DIR + "/M_ShushanBuilding"
ACTOR_LABEL = "ShushanBuildingPCG"
CUBE_PATH = "/Engine/BasicShapes/Cube"


def _log(text):
    unreal.log("SHUSHAN_PCG " + text)


def _warn(text):
    unreal.log_warning("SHUSHAN_PCG " + text)


def _iter_records():
    with open(BIN_PATH, "rb") as handle:
        magic, version, count = struct.unpack("<4sII", handle.read(12))
        if magic != b"SHPC" or version != 1:
            raise RuntimeError("bad point file")
        raw = handle.read(count * 40)
    if len(raw) != count * 40:
        raise RuntimeError("truncated point file")
    for index in range(count):
        yield struct.unpack_from("<10f", raw, index * 40)


def _transform(row):
    px, py, pz, qx, qy, qz, qw, sx, sy, sz = row
    rotation = unreal.Quat()
    rotation.x = qx
    rotation.y = qy
    rotation.z = qz
    rotation.w = qw
    transform = unreal.Transform()
    transform.translation = unreal.Vector(px, py, pz)
    transform.rotation = rotation
    transform.scale3d = unreal.Vector(sx, sy, sz)
    return transform


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def find_pcg_volume():
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label() == ACTOR_LABEL and actor.get_class().get_name() == "PCGVolume":
            return actor
    return None


def find_actor():
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label() != ACTOR_LABEL:
            continue
        if actor.get_class().get_name() == "PCGVolume":
            continue
        return actor
    return None


def count_instances(actor):
    total = 0
    seen = set()
    for comp in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
        path = comp.get_path_name()
        if path in seen:
            continue
        seen.add(path)
        total += int(comp.get_instance_count())
    return total


def ensure_material():
    if unreal.EditorAssetLibrary.does_asset_exist(MATERIAL_PATH):
        return unreal.EditorAssetLibrary.load_asset(MATERIAL_PATH)
    unreal.EditorAssetLibrary.make_directory(ASSET_DIR)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_ShushanBuilding",
        ASSET_DIR,
        unreal.Material,
        unreal.MaterialFactoryNew(),
    )
    library = unreal.MaterialEditingLibrary
    color = library.create_material_expression(
        material, unreal.MaterialExpressionConstant3Vector, -280, -40
    )
    color.set_editor_property("constant", unreal.LinearColor(0.82, 0.84, 0.86, 1.0))
    library.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = library.create_material_expression(
        material, unreal.MaterialExpressionConstant, -280, 140
    )
    rough.set_editor_property("r", 0.9)
    library.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    library.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    _log("material saved")
    return material


def _add_instances(comp, batch):
    try:
        comp.add_instances(batch, False, True)
    except TypeError:
        comp.add_instances(batch, False)


def spawn_buildings(material):
    if find_pcg_volume() is not None:
        _log("pcg volume already present")
        return 0
    existing = find_actor()
    if existing is not None and count_instances(existing) > 1000:
        count = count_instances(existing)
        _log("already placed %d" % count)
        return count
    if existing is not None:
        _actors().destroy_actor(existing)

    rotation = unreal.Rotator()
    rotation.pitch = 0.0
    rotation.yaw = 0.0
    rotation.roll = 0.0
    actor = _actors().spawn_actor_from_class(
        unreal.Actor, unreal.Vector(0.0, 0.0, 0.0), rotation
    )
    actor.set_actor_label(ACTOR_LABEL)
    try:
        actor.set_folder_path("PCG")
    except Exception:
        pass
    actor.set_actor_enable_collision(False)

    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = subsystem.k2_gather_subobject_data_for_instance(actor)
    if not handles:
        raise RuntimeError("actor has no subobject root")
    params = unreal.AddNewSubobjectParams()
    params.set_editor_property("parent_handle", handles[0])
    params.set_editor_property("new_class", unreal.HierarchicalInstancedStaticMeshComponent.static_class())
    added = subsystem.add_new_subobject(params)
    _log("subobject %s" % (added,))
    comps = actor.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent)
    if not comps:
        raise RuntimeError("instanced mesh component was not created")
    comp = comps[-1]
    mesh = unreal.EditorAssetLibrary.load_asset(CUBE_PATH)
    comp.set_static_mesh(mesh)
    if material:
        comp.set_material(0, material)
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_cast_shadow(False)

    batch = []
    total = 0
    for row in _iter_records():
        batch.append(_transform(row))
        if len(batch) >= 2000:
            _add_instances(comp, batch)
            total += len(batch)
            batch = []
            if total % 10000 == 0:
                _log("instances %d" % total)
    if batch:
        _add_instances(comp, batch)
        total += len(batch)
    _log("instances %d" % total)
    try:
        unreal.EditorAssetLibrary.save_directory(ASSET_DIR, False, True)
    except Exception as exc:
        _warn("asset save failed: %s" % exc)
    try:
        unreal.EditorLoadingAndSavingUtils.save_current_level()
        _log("level saved")
    except Exception as exc:
        _warn("level save failed: %s" % exc)
    _log("READY %d" % total)
    return total


def setup():
    if not os.path.isfile(BIN_PATH):
        _warn("missing " + BIN_PATH)
        return
    try:
        material = ensure_material()
    except Exception as exc:
        _warn("material failed: %s" % exc)
        material = None
    spawn_buildings(material)


def _tick(_delta_time):
    if getattr(unreal, "_shushan_pcg_done", False):
        return
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    if editor.get_editor_world() is None:
        return
    unreal._shushan_pcg_done = True
    try:
        setup()
    except Exception as exc:
        _warn("setup failed: %s" % exc)
    handle = getattr(unreal, "_shushan_pcg_handle", None)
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
    unreal._shushan_pcg_handle = None


def install():
    if getattr(unreal, "_shushan_pcg_handle", None):
        return
    register = getattr(unreal, "register_slate_post_tick_callback", None)
    if register is None:
        import _unreal_slate

        register = _unreal_slate.register_slate_post_tick_callback
    unreal._shushan_pcg_handle = register(_tick)
    _log("startup armed")


if __name__ == "__main__":
    setup()
