# -*- coding: utf-8 -*-
import os
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\import_anirtk_glb_skeletal.txt"
SRC = r"C:\Users\Admin\Desktop\anirtk\anirtk.glb"
DEST = "/Game/CesiumData/drone"
PIPE_SRC = "/Interchange/Pipelines/DefaultGLTFAssetsPipeline.DefaultGLTFAssetsPipeline"
PIPE_DST = "/Game/CesiumData/drone/AnirtkGLTFAssetsPipeline"
GLTF_PIPE = "/Interchange/Pipelines/DefaultGLTFPipeline.DefaultGLTFPipeline"
DISK = r"D:\UrealEngie\gameBaseFatapro\Content\CesiumData\drone"

def log(msg):
    unreal.log("IMPORT_ANIRTK_SKEL " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")

open(STATUS, "w", encoding="utf-8").write("")
log("begin skeletal import")
log("src_exists %s size %s" % (os.path.isfile(SRC), os.path.getsize(SRC) if os.path.isfile(SRC) else 0))

if not os.path.isfile(SRC):
    log("READY failed missing glb")
    raise RuntimeError("missing glb")

if not unreal.EditorAssetLibrary.does_directory_exist(DEST):
    unreal.EditorAssetLibrary.make_directory(DEST)
    log("created " + DEST)

if unreal.EditorAssetLibrary.does_asset_exist(PIPE_DST):
    unreal.EditorAssetLibrary.delete_asset(PIPE_DST)
    log("deleted old pipeline")

dup = unreal.EditorAssetLibrary.duplicate_asset(PIPE_SRC, PIPE_DST)
log("duplicated pipeline %s" % bool(dup))
pipeline = unreal.EditorAssetLibrary.load_asset(PIPE_DST)
if not pipeline:
    log("READY failed pipeline missing")
    raise RuntimeError("pipeline missing")

try:
    pipeline.set_editor_property("asset_name", "anirtk")
except Exception as exc:
    log("asset_name %s" % exc)
try:
    pipeline.set_editor_property("use_source_name_for_asset", False)
except Exception as exc:
    log("use_source_name %s" % exc)

common = pipeline.get_editor_property("common_meshes_properties")
common.set_editor_property("force_all_mesh_as_type", unreal.InterchangeForceMeshType.IFMT_SKELETAL_MESH)
mesh = pipeline.get_editor_property("mesh_pipeline")
mesh.set_editor_property("import_static_meshes", False)
mesh.set_editor_property("import_skeletal_meshes", True)
mesh.set_editor_property("combine_skeletal_meshes", True)
mesh.set_editor_property("create_physics_asset", False)
anim = pipeline.get_editor_property("animation_pipeline")
anim.set_editor_property("import_animations", True)
unreal.EditorAssetLibrary.save_asset(PIPE_DST, only_if_is_dirty=False)
log("pipeline configured force=%s skeletal=%s anim=%s" % (
    common.get_editor_property("force_all_mesh_as_type"),
    mesh.get_editor_property("import_skeletal_meshes"),
    anim.get_editor_property("import_animations"),
))

params = unreal.ImportAssetParameters()
params.set_editor_property("is_automated", True)
paths = [
    unreal.SoftObjectPath(GLTF_PIPE),
    unreal.SoftObjectPath(PIPE_DST + ".AnirtkGLTFAssetsPipeline"),
]
params.set_editor_property("override_pipelines", paths)
log("override pipelines set")

manager = unreal.InterchangeManager.get_interchange_manager_scripted()
source = unreal.InterchangeManager.create_source_data(SRC)
log("calling import_asset")
ok = manager.import_asset(DEST, source, params)
log("import_asset returned %s" % ok)

assets = unreal.EditorAssetLibrary.list_assets(DEST, recursive=True, include_folder=False)
log("folder_assets %d" % len(assets))
skel = []
anim_assets = []
static = []
for path in assets:
    try:
        unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    except Exception as exc:
        log("save %s %s" % (path, exc))
    obj = unreal.EditorAssetLibrary.load_asset(path)
    if isinstance(obj, unreal.SkeletalMesh):
        skel.append(path)
    elif isinstance(obj, unreal.AnimSequence):
        anim_assets.append(path)
    elif isinstance(obj, unreal.StaticMesh):
        static.append(path)
    log("asset %s" % path)

try:
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log("saved dirty packages")
except Exception as exc:
    log("save_dirty %s" % exc)

files = sorted(os.listdir(DISK)) if os.path.isdir(DISK) else []
log("disk_files %s" % ",".join(files))
log("skeletal %s" % ",".join(skel))
log("anim %s" % ",".join(anim_assets))
log("static_count %d" % len(static))

if skel and anim_assets:
    log("READY imported skeletal+anim")
elif skel:
    log("READY imported skeletal without anim")
else:
    log("READY failed no skeletal mesh")