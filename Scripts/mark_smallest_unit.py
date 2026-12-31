# -*- coding: utf-8 -*-
"""Mark the smallest Shushan PCG building unit in red and show it taken apart.

The live graph turns each footprint into one oriented box. The smallest kept
box is the unit: a ground plate (length x width) and the extrusion (height).
Red edges sit on that building. A copy to the east splits the plate and the
extrusion so the two parts read separately.
"""
import math
import struct

import unreal

BIN_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\buildings_points.bin"
ASSET_DIR = "/Game/PCG/ShushanBuildings"
MATERIAL_PATH = ASSET_DIR + "/M_ShushanUnitRed"
CUBE_PATH = "/Engine/BasicShapes/Cube"
VOLUME_LABEL = "ShushanBuildingPCG"
PREFIX = "ShushanSmallestUnit"
CELL_M = 2000.0
EDGE_M = 0.22
PLATE_M = 0.28
SPLIT_CM = 450.0
EAST_CM = 1400.0


def _log(text):
    unreal.log("SHUSHAN_UNIT " + text)


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _smallest():
    with open(BIN_PATH, "rb") as handle:
        magic, version, count = struct.unpack("<4sII", handle.read(12))
        if magic != b"SHPC" or version != 1:
            raise RuntimeError("bad building points")
        raw = handle.read(count * 40)
    best = None
    for index in range(count):
        px, py, pz, qx, qy, qz, qw, sx, sy, sz = struct.unpack_from("<10f", raw, index * 40)
        volume = sx * sy * sz
        if best is None or volume < best[0]:
            best = (volume, index, px, py, pz, qx, qy, qz, qw, sx, sy, sz)
    return best


def _quat(x, y, z, w):
    quat = unreal.Quat()
    quat.x = float(x)
    quat.y = float(y)
    quat.z = float(z)
    quat.w = float(w)
    return quat


def _qmul(a, b):
    ax, ay, az, aw = a.x, a.y, a.z, a.w
    bx, by, bz, bw = b.x, b.y, b.z, b.w
    return _quat(
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    )


def _rotate(quat, x, y, z):
    vector = unreal.MathLibrary.quat_rotate_vector(quat, unreal.Vector(x, y, z))
    return vector.x, vector.y, vector.z


def _rotator(quat):
    try:
        return unreal.MathLibrary.quat_rotator(quat)
    except Exception:
        return quat.rotator()


def _volume():
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label() == VOLUME_LABEL and actor.get_class().get_name() == "PCGVolume":
            return actor
    return None


def _clear():
    doomed = []
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label().startswith(PREFIX):
            doomed.append(actor)
    for actor in doomed:
        _actors().destroy_actor(actor)
    return len(doomed)


def ensure_material():
    if unreal.EditorAssetLibrary.does_asset_exist(MATERIAL_PATH):
        material = unreal.EditorAssetLibrary.load_asset(MATERIAL_PATH)
        if material is not None:
            return material
    unreal.EditorAssetLibrary.make_directory(ASSET_DIR)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_ShushanUnitRed",
        ASSET_DIR,
        unreal.Material,
        unreal.MaterialFactoryNew(),
    )
    try:
        material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    except Exception as exc:
        _log("unlit shading skipped %s" % exc)
    try:
        material.set_editor_property("two_sided", True)
    except Exception:
        pass
    library = unreal.MaterialEditingLibrary
    color = library.create_material_expression(
        material, unreal.MaterialExpressionConstant3Vector, -280, 0
    )
    color.set_editor_property("constant", unreal.LinearColor(1.0, 0.02, 0.01, 1.0))
    library.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    library.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    library.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    _log("red material saved")
    return material


def _spawn(cube, material, volume, label, location, quat, scale):
    actor = _actors().spawn_actor_from_class(
        unreal.StaticMeshActor, unreal.Vector(location[0], location[1], location[2]), _rotator(quat)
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
    if volume is not None:
        try:
            actor.attach_to_actor(
            volume,
            "None",
            unreal.AttachmentRule.KEEP_WORLD,
            unreal.AttachmentRule.KEEP_WORLD,
            unreal.AttachmentRule.KEEP_WORLD,
            False,
        )
        except Exception as exc:
            _log("attach skipped %s" % exc)
    return actor


def _frame(px, py, pz):
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    target = unreal.Vector(px + EAST_CM * 0.5, py, pz + 200.0)
    camera = unreal.Vector(px + EAST_CM * 0.5, py + 2200.0, pz + 1600.0)
    rotation = unreal.MathLibrary.find_look_at_rotation(camera, target)
    editor.set_level_viewport_camera_info(camera, rotation)
    _log("camera %.0f %.0f %.0f" % (camera.x, camera.y, camera.z))


def setup():
    volume_m, index, px, py, pz, qx, qy, qz, qw, sx, sy, sz = _smallest()
    removed = _clear()
    material = ensure_material()
    cube = unreal.EditorAssetLibrary.load_asset(CUBE_PATH)
    volume = _volume()
    if cube is None:
        raise RuntimeError("engine cube missing")
    if volume is None:
        _log("pcg volume missing, marker still spawned")

    building = _quat(qx, qy, qz, qw)
    yaw90 = _quat(0.0, 0.0, math.sin(math.pi / 4.0), math.cos(math.pi / 4.0))
    x_to_z = _quat(0.0, -math.sin(math.pi / 4.0), 0.0, math.cos(math.pi / 4.0))
    hx = sx * 50.0
    hy = sy * 50.0
    hz = sz * 50.0
    spawned = 0

    def place(label, lx, ly, lz, quat, scale, shift):
        nonlocal spawned
        ox, oy, oz = _rotate(building, lx, ly, lz)
        _spawn(
            cube,
            material,
            volume,
            label,
            (px + ox + shift[0], py + oy + shift[1], pz + oz + shift[2]),
            quat,
            scale,
        )
        spawned += 1

    piece = 0
    for sy_sign in (-1.0, 1.0):
        for sz_sign in (-1.0, 1.0):
            place("%s_Edge_%02d" % (PREFIX, piece), 0.0, sy_sign * hy, sz_sign * hz, building, (sx, EDGE_M, EDGE_M), (0.0, 0.0, 0.0))
            piece += 1
    along_y = _qmul(building, yaw90)
    for sx_sign in (-1.0, 1.0):
        for sz_sign in (-1.0, 1.0):
            place("%s_Edge_%02d" % (PREFIX, piece), sx_sign * hx, 0.0, sz_sign * hz, along_y, (sy, EDGE_M, EDGE_M), (0.0, 0.0, 0.0))
            piece += 1
    along_z = _qmul(building, x_to_z)
    for sx_sign in (-1.0, 1.0):
        for sy_sign in (-1.0, 1.0):
            place("%s_Edge_%02d" % (PREFIX, piece), sx_sign * hx, sy_sign * hy, 0.0, along_z, (sz, EDGE_M, EDGE_M), (0.0, 0.0, 0.0))
            piece += 1

    east = (EAST_CM, 0.0, 0.0)
    plate_z = -hz + PLATE_M * 50.0
    place("%s_Footprint" % PREFIX, 0.0, 0.0, plate_z, building, (sx, sy, PLATE_M), east)
    extrude_z = plate_z + PLATE_M * 50.0 + SPLIT_CM + hz
    place("%s_Extrusion" % PREFIX, 0.0, 0.0, extrude_z, building, (sx, sy, sz), east)

    ix = math.floor((px / 100.0) / CELL_M)
    iy = math.floor((py / 100.0) / CELL_M)
    chunk = int((ix + 64) * 1000 + (iy + 64))
    _frame(px, py, pz)
    unreal.EditorLevelLibrary.save_current_level()
    _log(
        "READY index %d chunk %d size %.2f x %.2f x %.2f m volume %.1f removed %d parts %d"
        % (index, chunk, sx, sy, sz, volume_m, removed, spawned)
    )
    return spawned


setup()
