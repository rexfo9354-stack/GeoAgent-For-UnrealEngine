# -*- coding: utf-8 -*-
"""Place D:\\地图.tif on the Cesium ground at its GeoTIFF extent.

EPSG:3857, upper-left tie point and pixel scale from the file. The sheet is
826.18 m east-west by 703.76 m north-south, centered near lon 117.19093,
lat 31.85782. Ground height is the mean of the four DEM corners.
"""
import math

import unreal

PNG_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\district_aerial.png"
ASSET_DIR = "/Game/MapOverlay"
TEXTURE_PATH = ASSET_DIR + "/district_aerial"
PLANE_PATH = "/Engine/BasicShapes/Plane"
MATERIAL_PATH = ASSET_DIR + "/M_DistrictAerial"
LABEL = "ShushanAerialMap"

# GeoTIFF ModelTiepoint (pixel 0,0 -> mercator meters) and ModelPixelScale.
TIE_X = 13045222.023612456
TIE_Y = 3745014.1366126356
PIXEL_M = 0.2985821417389814
PIXELS_X = 2767
PIXELS_Y = 2357
WIDTH_M = PIXELS_X * PIXEL_M
HEIGHT_M = PIXELS_Y * PIXEL_M
GROUND_H = 33.0

ORIGIN_LON = 117.17079
ORIGIN_LAT = 31.84059
ORIGIN_H = 284.0
A = 6378137.0
F = 1.0 / 298.257223563
E2 = F * (2.0 - F)
MERC = 20037508.342789244


def _log(text):
    unreal.log("SHUSHAN_MAP " + text)


def _warn(text):
    unreal.log_warning("SHUSHAN_MAP " + text)


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _lla_to_esu_cm(lon, lat, height):
    lon_r = math.radians(lon)
    lat_r = math.radians(lat)
    sl, cl = math.sin(lat_r), math.cos(lat_r)
    so, co = math.sin(lon_r), math.cos(lon_r)
    n = A / math.sqrt(1.0 - E2 * sl * sl)
    x = (n + height) * cl * co
    y = (n + height) * cl * so
    z = (n * (1.0 - E2) + height) * sl
    olon = math.radians(ORIGIN_LON)
    olat = math.radians(ORIGIN_LAT)
    osl, ocl = math.sin(olat), math.cos(olat)
    oso, oco = math.sin(olon), math.cos(olon)
    on = A / math.sqrt(1.0 - E2 * osl * osl)
    ox = (on + ORIGIN_H) * ocl * oco
    oy = (on + ORIGIN_H) * ocl * oso
    oz = (on * (1.0 - E2) + ORIGIN_H) * osl
    dx, dy, dz = x - ox, y - oy, z - oz
    east = -oso * dx + oco * dy
    north = -osl * oco * dx - osl * oso * dy + ocl * dz
    up = ocl * oco * dx + ocl * oso * dy + osl * dz
    return east * 100.0, -north * 100.0, up * 100.0


def _merc_to_lonlat(x_m, y_m):
    lon = x_m / MERC * 180.0
    lat = math.degrees(math.atan(math.sinh(y_m / MERC * math.pi)))
    return lon, lat


def _center_cm():
    lon, lat = _merc_to_lonlat(TIE_X + WIDTH_M * 0.5, TIE_Y - HEIGHT_M * 0.5)
    return _lla_to_esu_cm(lon, lat, GROUND_H), lon, lat


def _import_texture():
    unreal.EditorAssetLibrary.make_directory(ASSET_DIR)
    # Reimport in place (no delete) so dual editor instances stay stable.
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", PNG_PATH)
    task.set_editor_property("destination_path", ASSET_DIR)
    task.set_editor_property("destination_name", "district_aerial")
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.EditorAssetLibrary.load_asset(TEXTURE_PATH)
    if texture is None:
        raise RuntimeError("aerial texture import failed")
    try:
        texture.set_editor_property("srgb", True)
    except Exception:
        pass
    unreal.EditorAssetLibrary.save_loaded_asset(texture)
    return texture


def _material(texture):
    if unreal.EditorAssetLibrary.does_asset_exist(MATERIAL_PATH):
        unreal.EditorAssetLibrary.delete_asset(MATERIAL_PATH)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_DistrictAerial", ASSET_DIR, unreal.Material, unreal.MaterialFactoryNew()
    )
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    try:
        material.set_editor_property("two_sided", True)
    except Exception:
        pass
    library = unreal.MaterialEditingLibrary
    sample = library.create_material_expression(material, unreal.MaterialExpressionTextureSample, -280, 0)
    sample.set_editor_property("texture", texture)
    # Engine plane V=0 sits on local +Y (south). The image top is north, so flip V.
    coord = library.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -980, 0)
    mask_u = library.create_material_expression(material, unreal.MaterialExpressionComponentMask, -720, -80)
    mask_u.set_editor_property("r", True)
    mask_u.set_editor_property("g", False)
    mask_u.set_editor_property("b", False)
    mask_u.set_editor_property("a", False)
    mask_v = library.create_material_expression(material, unreal.MaterialExpressionComponentMask, -720, 80)
    mask_v.set_editor_property("r", False)
    mask_v.set_editor_property("g", True)
    mask_v.set_editor_property("b", False)
    mask_v.set_editor_property("a", False)
    flip_v = library.create_material_expression(material, unreal.MaterialExpressionOneMinus, -480, 80)
    append = library.create_material_expression(material, unreal.MaterialExpressionAppendVector, -280, 160)
    library.connect_material_expressions(coord, "", mask_u, "")
    library.connect_material_expressions(coord, "", mask_v, "")
    library.connect_material_expressions(mask_v, "", flip_v, "")
    library.connect_material_expressions(mask_u, "", append, "A")
    library.connect_material_expressions(flip_v, "", append, "B")
    library.connect_material_expressions(append, "", sample, "Coordinates")
    library.connect_material_property(sample, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    library.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    return material


def _load_plane():
    mesh = unreal.EditorAssetLibrary.load_asset(PLANE_PATH)
    if mesh is None:
        raise RuntimeError("engine plane missing")
    return mesh


def _clear():
    doomed = []
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label() == LABEL:
            doomed.append(actor)
    for actor in doomed:
        _actors().destroy_actor(actor)
    return len(doomed)


def _spawn(mesh, material, origin):
    actor = _actors().spawn_actor_from_class(
        unreal.StaticMeshActor,
        unreal.Vector(origin[0], origin[1], origin[2]),
        unreal.Rotator(0.0, 0.0, 0.0),
    )
    actor.set_actor_label(LABEL)
    try:
        actor.set_folder_path("Map")
    except Exception:
        pass
    actor.set_actor_scale3d(unreal.Vector(WIDTH_M, HEIGHT_M, 1.0))
    component = actor.static_mesh_component
    component.set_static_mesh(mesh)
    component.set_material(0, material)
    try:
        component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    except Exception:
        pass
    try:
        component.set_editor_property("cast_shadow", False)
    except Exception:
        pass
    return actor


def _frame(origin):
    camera = unreal.Vector(origin[0], origin[1] - 28000.0, origin[2] + 72000.0)
    target = unreal.Vector(origin[0], origin[1], origin[2])
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    editor.set_level_viewport_camera_info(camera, unreal.MathLibrary.find_look_at_rotation(camera, target))


def setup():
    removed = _clear()
    origin, lon, lat = _center_cm()
    texture = _import_texture()
    material = _material(texture)
    mesh = _load_plane()
    _spawn(mesh, material, origin)
    _frame(origin)
    try:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    except Exception:
        unreal.EditorLevelLibrary.save_current_level()
    msg = (
        "READY removed %d center %.5f %.5f size %.1f x %.1f m pos %.1f %.1f %.1f"
        % (removed, lon, lat, WIDTH_M, HEIGHT_M, origin[0], origin[1], origin[2])
    )
    _log(msg)
    try:
        with open(r"D:\UrealEngie\gameBaseFatapro\Saved\shushan_map_status.txt", "w", encoding="utf-8") as f:
            f.write(msg + "\n")
    except Exception:
        pass


setup()
