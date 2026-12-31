# -*- coding: utf-8 -*-
"""Import anirt1k.fbx into /Game/CesiumData/drone2 as a combined static mesh."""
import os
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\import_anirt1k_fbx.txt"
SRC = r"C:\Users\Admin\Desktop\anirtk\anirt1k.fbx"
DEST = "/Game/CesiumData/drone2"
NAME = "anirt1k"
DISK = r"D:\UrealEngie\gameBaseFatapro\Content\CesiumData\drone2"


def log(msg):
    unreal.log("IMPORT_ANIRT1K " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def set_prop(obj, name, value):
    try:
        obj.set_editor_property(name, value)
        log("set %s" % name)
        return True
    except Exception as exc:
        log("prop %s %s" % (name, exc))
        return False


def enum_value(enum_cls, *names):
    for name in names:
        if hasattr(enum_cls, name):
            return getattr(enum_cls, name)
    raise AttributeError("%s missing %s" % (enum_cls, names))


open(STATUS, "w", encoding="utf-8").write("")
log("begin static import")
log("src_exists %s size %s" % (
    os.path.isfile(SRC),
    os.path.getsize(SRC) if os.path.isfile(SRC) else 0,
))

if not os.path.isfile(SRC):
    log("READY failed missing fbx")
    raise RuntimeError("missing fbx")

if not unreal.EditorAssetLibrary.does_directory_exist(DEST):
    unreal.EditorAssetLibrary.make_directory(DEST)
    log("created " + DEST)

task = unreal.AssetImportTask()
task.filename = SRC
task.destination_path = DEST
task.destination_name = NAME
task.replace_existing = True
task.automated = True
task.save = True

options = unreal.FbxImportUI()
set_prop(options, "automated_import_should_detect_type", False)
set_prop(options, "import_mesh", True)
set_prop(options, "import_as_skeletal", False)
set_prop(options, "import_materials", True)
set_prop(options, "import_textures", False)
set_prop(options, "import_animations", False)
set_prop(options, "create_physics_asset", False)
try:
    options.set_editor_property(
        "mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH
    )
    options.set_editor_property(
        "original_import_type", unreal.FBXImportType.FBXIT_STATIC_MESH
    )
    log("set mesh_type static")
except Exception as exc:
    log("mesh_type %s" % exc)

static = options.static_mesh_import_data
set_prop(static, "combine_meshes", True)
set_prop(static, "auto_generate_collision", False)
set_prop(static, "generate_lightmap_u_vs", False)
set_prop(static, "build_nanite", False)
set_prop(static, "remove_degenerates", True)
set_prop(static, "convert_scene", True)
set_prop(static, "import_uniform_scale", 1.0)
set_prop(static, "compute_weighted_normals", False)
try:
    set_prop(
        static,
        "normal_import_method",
        enum_value(
            unreal.FBXNormalImportMethod,
            "FBXNIM_IMPORT_NORMALS_AND_TANGENTS",
            "IMPORT_NORMALS_AND_TANGENTS",
        ),
    )
except Exception as exc:
    log("normal_import %s" % exc)
try:
    set_prop(
        static,
        "normal_generation_method",
        enum_value(
            unreal.FBXNormalGenerationMethod,
            "BUILT_IN",
            "BuiltIn",
            "BUILTIN",
        ),
    )
except Exception as exc:
    log("normal_generation %s" % exc)

task.options = options
log("importing %s -> %s/%s" % (SRC, DEST, NAME))
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

imported = []
try:
    imported = list(task.imported_object_paths or [])
except Exception as exc:
    log("imported_object_paths %s" % exc)
log("imported_count %d" % len(imported))
for path in imported:
    log("imported %s" % path)

assets = unreal.EditorAssetLibrary.list_assets(
    DEST, recursive=True, include_folder=False
)
log("folder_assets %d" % len(assets))
mesh_path = None
for path in assets:
    log("asset %s" % path)
    if path.split(".")[0] == "%s/%s" % (DEST, NAME):
        mesh_path = path
    try:
        unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    except Exception as exc:
        log("save %s %s" % (path, exc))

if mesh_path:
    mesh = unreal.EditorAssetLibrary.load_asset(mesh_path)
    log("mesh_class %s" % (mesh.get_class().get_name() if mesh else "none"))
    if mesh:
        try:
            log("mesh_lods %s" % mesh.get_num_lods())
        except Exception as exc:
            log("mesh_lods %s" % exc)
        try:
            bounds = mesh.get_bounds()
            origin = bounds.origin
            extent = bounds.box_extent
            log(
                "mesh_bounds origin=(%.2f,%.2f,%.2f) extent=(%.2f,%.2f,%.2f)"
                % (origin.x, origin.y, origin.z, extent.x, extent.y, extent.z)
            )
        except Exception as exc:
            log("mesh_bounds %s" % exc)
        try:
            log("mesh_sections %s" % mesh.get_num_sections(0))
        except Exception as exc:
            log("mesh_sections %s" % exc)

files = sorted(os.listdir(DISK)) if os.path.isdir(DISK) else []
log("disk_files %s" % ",".join(files))

if mesh_path:
    log("READY imported %d" % len(assets))
else:
    log("READY failed no mesh asset")
