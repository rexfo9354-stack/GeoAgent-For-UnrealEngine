# -*- coding: utf-8 -*-
import os
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\import_anirtk_glb.txt"
SRC = r"C:\Users\Admin\Desktop\anirtk\anirtk.glb"
DEST = "/Game/CesiumData/drone"
NAME = "anirtk"

def log(msg):
    unreal.log("IMPORT_ANIRTK_GLB " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")

open(STATUS, "w", encoding="utf-8").write("")
log("begin")
log("src_exists %s size %s" % (os.path.isfile(SRC), os.path.getsize(SRC) if os.path.isfile(SRC) else 0))

if not os.path.isfile(SRC):
    log("READY failed missing glb")
    raise RuntimeError("missing glb")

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

assets = unreal.EditorAssetLibrary.list_assets(DEST, recursive=True, include_folder=False)
log("folder_assets %d" % len(assets))
for path in assets:
    log("asset %s" % path)
    try:
        unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    except Exception as exc:
        log("save %s %s" % (path, exc))

disk = r"D:\UrealEngie\gameBaseFatapro\Content\CesiumData\drone"
files = sorted(os.listdir(disk)) if os.path.isdir(disk) else []
log("disk_files %s" % ",".join(files))

has_mesh = any("anirtk" in p.lower() and ("SkeletalMesh" in str(unreal.EditorAssetLibrary.load_asset(p).__class__) or True) for p in assets)
skel = [p for p in assets if unreal.EditorAssetLibrary.load_asset(p) and isinstance(unreal.EditorAssetLibrary.load_asset(p), unreal.SkeletalMesh)]
anim = [p for p in assets if unreal.EditorAssetLibrary.load_asset(p) and isinstance(unreal.EditorAssetLibrary.load_asset(p), unreal.AnimSequence)]
static = [p for p in assets if unreal.EditorAssetLibrary.load_asset(p) and isinstance(unreal.EditorAssetLibrary.load_asset(p), unreal.StaticMesh)]
log("skeletal %s" % ",".join(skel))
log("anim %s" % ",".join(anim))
log("static %s" % ",".join(static))

if skel and anim:
    log("READY imported skeletal+anim")
elif assets:
    log("READY imported assets without skeletal anim pair")
else:
    log("READY failed no assets")