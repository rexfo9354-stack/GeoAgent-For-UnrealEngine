# -*- coding: utf-8 -*-
"""Pull five real white-model masses out beside the halls.

Each one is the oriented box from the Shushan building layer, split into the
footprint plate and the lifted extrusion so the mass can be read on its own.
"""
import math

import unreal

ANCHOR = "ShushanSmallestUnit_Extrusion"
PREFIX = "ShushanWhite"
MATERIAL_PATH = "/Game/PCG/ShushanBuildings/M_ShushanBuilding"
CUBE_PATH = "/Engine/BasicShapes/Cube"
GAP_M = 12.0
CLEAR_M = 18.0
GROUND_CM = -209.0
MASSES = (
    ("house", 9.11, 8.78, 6.0),
    ("block", 17.46, 16.05, 36.0),
    ("slab", 29.92, 18.26, 18.0),
    ("tower", 19.25, 11.40, 108.0),
    ("podium", 73.32, 38.22, 12.0),
)


def _log(text):
    unreal.log("SHUSHAN_WHITE " + text)


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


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


def _clear():
    doomed = []
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label().startswith(PREFIX):
            doomed.append(actor)
    for actor in doomed:
        _actors().destroy_actor(actor)
    return len(doomed)


def _material():
    if unreal.EditorAssetLibrary.does_asset_exist(MATERIAL_PATH):
        return unreal.EditorAssetLibrary.load_asset(MATERIAL_PATH)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_ShushanBuilding",
        "/Game/PCG/ShushanBuildings",
        unreal.Material,
        unreal.MaterialFactoryNew(),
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


def setup():
    anchor = None
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label() == ANCHOR:
            anchor = actor
            break
    if anchor is None:
        raise RuntimeError("missing " + ANCHOR)
    xform = anchor.get_actor_transform()
    origin = (xform.translation.x, xform.translation.y, xform.translation.z)
    rotation = xform.rotation
    quat = _qnorm((rotation.x, rotation.y, rotation.z, rotation.w))
    unreal_quat = _quat(quat[0], quat[1], quat[2], quat[3])
    removed = _clear()
    material = _material()
    cube = unreal.EditorAssetLibrary.load_asset(CUBE_PATH)
    cursor = 0.0
    centers = []
    for name, sx, sy, sz in MASSES:
        half = sx * 0.5
        center = cursor + half
        centers.append((name, sx, sy, sz, center))
        cursor = center + half + CLEAR_M
    span = cursor - CLEAR_M
    plate_z = GROUND_CM + 15.0
    for name, sx, sy, sz, center in centers:
        x_cm = -center * 100.0
        ox, oy, oz = _qrot(quat, (x_cm, 0.0, plate_z))
        _spawn(
            cube,
            material,
            "%s_%s_Footprint" % (PREFIX, name),
            (origin[0] + ox, origin[1] + oy, origin[2] + oz),
            unreal_quat,
            (sx, sy, 0.3),
        )
        mass_z = GROUND_CM + GAP_M * 100.0 + sz * 50.0
        ox, oy, oz = _qrot(quat, (x_cm, 0.0, mass_z))
        _spawn(
            cube,
            material,
            "%s_%s_Mass" % (PREFIX, name),
            (origin[0] + ox, origin[1] + oy, origin[2] + oz),
            unreal_quat,
            (sx, sy, sz),
        )
    mid = -span * 50.0
    right = _qrot(quat, (1.0, 0.0, 0.0))
    forward = _qrot(quat, (0.0, 1.0, 0.0))
    focus = (
        origin[0] + right[0] * mid,
        origin[1] + right[1] * mid,
        origin[2] + GROUND_CM + 2800.0,
    )
    distance = max(16000.0, span * 100.0 * 0.85)
    camera = unreal.Vector(
        focus[0] + forward[0] * distance,
        focus[1] + forward[1] * distance,
        focus[2] + 1800.0,
    )
    target = unreal.Vector(focus[0], focus[1], focus[2])
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    editor.set_level_viewport_camera_info(camera, unreal.MathLibrary.find_look_at_rotation(camera, target))
    unreal.EditorLevelLibrary.save_current_level()
    _log("READY removed %d masses %d span %.0f m" % (removed, len(MASSES), span))


setup()
