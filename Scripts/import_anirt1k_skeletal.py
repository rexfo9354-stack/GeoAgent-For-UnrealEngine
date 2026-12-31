# -*- coding: utf-8 -*-
"""Reimport the baked anirt1k skeletal FBX into /Game/CesiumData/drone2.

Removes the previous StaticMesh asset named ``anirt1k`` first (if present),
then imports SkeletalMesh + Skeleton + AnimSequence with materials reused or
replaced in place.
"""
import os
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\import_anirt1k_skeletal.txt"
SRC = r"D:\UrealEngie\gameBaseFatapro\Saved\anirt1k_skeletal.fbx"
DEST = "/Game/CesiumData/drone2"
NAME = "anirt1k"
OLD_MESH = DEST + "/" + NAME
DISK = r"D:\UrealEngie\gameBaseFatapro\Content\CesiumData\drone2"


def log(msg):
    unreal.log("IMPORT_ANIRT1K_SKEL " + str(msg))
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


def describe_asset(obj):
    if obj is None:
        return "None"
    return "%s(%s)" % (obj.get_path_name(), obj.get_class().get_name())


open(STATUS, "w", encoding="utf-8").write("")
log("begin skeletal import")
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

# Remove the old StaticMesh under the same asset name before importing a
# SkeletalMesh at that path. Materials are kept and can be overwritten/reused.
if unreal.EditorAssetLibrary.does_asset_exist(OLD_MESH):
    old_obj = unreal.EditorAssetLibrary.load_asset(OLD_MESH)
    log("existing_asset_before %s" % describe_asset(old_obj))
    deleted = bool(unreal.EditorAssetLibrary.delete_asset(OLD_MESH))
    log("deleted_old_asset %s now_exists %s" % (
        deleted,
        unreal.EditorAssetLibrary.does_asset_exist(OLD_MESH),
    ))
    if not deleted and unreal.EditorAssetLibrary.does_asset_exist(OLD_MESH):
        log("READY failed could not delete old asset %s" % OLD_MESH)
        raise RuntimeError("could not delete old asset")
else:
    log("old asset not present")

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
set_prop(options, "import_as_skeletal", True)
set_prop(options, "import_materials", True)
set_prop(options, "import_textures", False)
set_prop(options, "import_animations", True)
set_prop(options, "create_physics_asset", False)
try:
    options.set_editor_property(
        "mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH
    )
    options.set_editor_property(
        "original_import_type", unreal.FBXImportType.FBXIT_SKELETAL_MESH
    )
    log("set mesh_type skeletal")
except Exception as exc:
    log("mesh_type %s" % exc)

# Optional animation-name override (StrProperty on FbxImportUI in UE 5.3).
set_prop(options, "override_animation_name", "anirt1k_RotorSpin")

skel = options.skeletal_mesh_import_data
set_prop(skel, "import_meshes_in_bone_hierarchy", True)
set_prop(skel, "import_morph_targets", False)
set_prop(skel, "update_skeleton_reference_pose", False)
set_prop(skel, "use_t0_as_ref_pose", False)
set_prop(skel, "preserve_smoothing_groups", True)
set_prop(skel, "convert_scene", True)
set_prop(skel, "import_uniform_scale", 1.0)
set_prop(skel, "compute_weighted_normals", False)
try:
    log("normal_import_method_readback %s" % skel.get_editor_property("normal_import_method"))
    log("normal_generation_method_readback %s" % skel.get_editor_property("normal_generation_method"))
    log("import_uniform_scale_readback %s" % skel.get_editor_property("import_uniform_scale"))
except Exception as exc:
    log("options_readback %s" % exc)
try:
    set_prop(
        skel,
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
        skel,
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

anim = options.anim_sequence_import_data
set_prop(anim, "import_bone_tracks", True)
set_prop(anim, "remove_redundant_keys", False)
try:
    set_prop(
        anim,
        "animation_length",
        enum_value(
            unreal.FBXAnimationLengthImportType,
            "FBXALIT_IMPORTED",
            "FBXALIT_EXPORTED_TIME",
        ),
    )
except Exception as exc:
    log("animation_length %s" % exc)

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

asset_paths = unreal.EditorAssetLibrary.list_assets(
    DEST, recursive=True, include_folder=False
)
log("folder_assets %d" % len(asset_paths))

skeletal_meshes = []
skeletons = []
anim_sequences = []
static_meshes = []
physics_assets = []
other_assets = []
for path in asset_paths:
    obj = None
    try:
        obj = unreal.EditorAssetLibrary.load_asset(path)
    except Exception as exc:
        log("load %s %s" % (path, exc))
    if isinstance(obj, unreal.SkeletalMesh):
        skeletal_meshes.append((path, obj))
    elif isinstance(obj, unreal.Skeleton):
        skeletons.append((path, obj))
    elif isinstance(obj, unreal.AnimSequence):
        anim_sequences.append((path, obj))
    elif isinstance(obj, unreal.StaticMesh):
        static_meshes.append((path, obj))
    elif isinstance(obj, unreal.PhysicsAsset):
        physics_assets.append((path, obj))
    else:
        other_assets.append((path, obj))
    log("asset %s class=%s" % (
        path, obj.get_class().get_name() if obj else "none",
    ))
    try:
        unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    except Exception as exc:
        log("save %s %s" % (path, exc))

for path, mesh in skeletal_meshes:
    log("skeletal_mesh %s" % path)
    try:
        skeleton_obj = mesh.get_editor_property("skeleton")
        log("skeletal_skeleton %s" % describe_asset(skeleton_obj))
    except Exception as exc:
        log("skeletal_skeleton %s" % exc)
    try:
        log("skeletal_lods %s" % mesh.get_num_lods())
    except Exception as exc:
        log("skeletal_lods %s" % exc)
    for method_name in (
        "get_num_vertices",
        "get_num_triangles",
        "get_num_vertex_colors",
    ):
        if hasattr(mesh, method_name):
            try:
                log("skeletal_%s %s" % (
                    method_name,
                    getattr(mesh, method_name)(0),
                ))
            except Exception as exc:
                log("skeletal_%s %s" % (method_name, exc))
    try:
        bounds = mesh.get_bounds()
        origin = bounds.origin
        extent = bounds.box_extent
        log(
            "skeletal_bounds origin=(%.2f,%.2f,%.2f) extent=(%.2f,%.2f,%.2f)"
            % (origin.x, origin.y, origin.z, extent.x, extent.y, extent.z)
        )
    except Exception as exc:
        log("skeletal_bounds %s" % exc)
    try:
        materials = mesh.get_editor_property("materials")
        log("skeletal_materials %d" % len(materials))
        for index, material in enumerate(materials):
            slot = material.get_editor_property("material_slot_name")
            imported_slot = material.get_editor_property("imported_material_slot_name")
            interface = material.get_editor_property("material_interface")
            log("skeletal_material[%d] slot=%s imported_slot=%s asset=%s" % (
                index,
                slot,
                imported_slot,
                interface.get_path_name() if interface else "None",
            ))
    except Exception as exc:
        log("skeletal_materials %s" % exc)

for path, skeleton_obj in skeletons:
    log("skeleton %s" % path)
    try:
        log("skeleton_bone_count %d" % len(skeleton_obj.get_editor_property("bone_tree")))
    except Exception as exc:
        log("skeleton_bone_tree %s" % exc)
    for method in ("get_bone_names", "get_reference_pose"):
        if hasattr(skeleton_obj, method):
            log("skeleton_has_%s True" % method)
    try:
        names = skeleton_obj.get_bone_names()
        log("skeleton_bones %s" % ",".join(str(n) for n in names))
    except Exception as exc:
        log("skeleton_bones %s" % exc)

for path, sequence in anim_sequences:
    log("anim_sequence %s" % path)
    for getter_name, getter in (
        ("sequence_length_prop", lambda: sequence.get_editor_property("sequence_length")),
        ("play_length", lambda: sequence.get_play_length()),
    ):
        try:
            log("anim_%s %s" % (getter_name, getter()))
        except Exception as exc:
            log("anim_%s %s" % (getter_name, exc))
    try:
        raw = sequence.get_editor_property("raw_animation_data")
        track_names = raw.get_editor_property("track_names")
        log("anim_track_names %d %s" % (
            len(track_names), ",".join(str(n) for n in track_names),
        ))
    except Exception as exc:
        log("anim_track_names %s" % exc)
    try:
        log("anim_rate_scale %s" % sequence.get_editor_property("rate_scale"))
    except Exception as exc:
        log("anim_rate_scale %s" % exc)
    try:
        log("anim_number_of_sampled_keys %s" % sequence.get_editor_property("number_of_sampled_keys"))
    except Exception as exc:
        log("anim_number_of_sampled_keys %s" % exc)

try:
    saved_dir = bool(unreal.EditorAssetLibrary.save_directory(
        DEST, only_if_is_dirty=False, recursive=True
    ))
    log("saved_directory %s" % saved_dir)
except Exception as exc:
    log("saved_directory %s" % exc)

files = sorted(os.listdir(DISK)) if os.path.isdir(DISK) else []
log("disk_files %d %s" % (len(files), ",".join(files)))

log("skeletal_count %d" % len(skeletal_meshes))
log("skeleton_count %d" % len(skeletons))
log("anim_count %d" % len(anim_sequences))
log("static_count %d" % len(static_meshes))
log("physics_count %d" % len(physics_assets))
log("other_count %d" % len(other_assets))

if skeletal_meshes and anim_sequences and not static_meshes:
    log("READY imported skeletal+anim")
elif skeletal_meshes and anim_sequences:
    log("READY imported skeletal+anim with static assets")
elif skeletal_meshes:
    log("READY imported skeletal without anim")
else:
    log("READY failed no skeletal mesh")
