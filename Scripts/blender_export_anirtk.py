# -*- coding: utf-8 -*-
"""Re-export anirtk.fbx with triangulated tangents so UE can skip tangent rebuild."""
import os
import sys

import bpy

SRC = r"C:\Users\Admin\Desktop\anirtk\anirtk.fbx"
DST = r"D:\UrealEngie\gameBaseFatapro\Saved\anirtk_tangents.fbx"
LOG = r"D:\UrealEngie\gameBaseFatapro\Saved\blender_export_anirtk.txt"


def log(msg):
    print(msg)
    with open(LOG, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(LOG, "w", encoding="utf-8").write("")
log("begin")
bpy.ops.wm.read_factory_settings(use_empty=True)
log("import " + SRC)
bpy.ops.import_scene.fbx(filepath=SRC, automatic_bone_orientation=False)
meshes = [obj for obj in bpy.data.objects if obj.type == "MESH"]
arms = [obj for obj in bpy.data.objects if obj.type == "ARMATURE"]
log("objects %d meshes %d armatures %d actions %d" % (
    len(bpy.data.objects), len(meshes), len(arms), len(bpy.data.actions)
))
for obj in meshes:
    mesh = obj.data
    mesh.calc_tangents()
    log("mesh %s verts %d polys %d loops %d uv %d" % (
        obj.name, len(mesh.vertices), len(mesh.polygons), len(mesh.loops), len(mesh.uv_layers)
    ))
for arm in arms:
    log("armature %s bones %d" % (arm.name, len(arm.data.bones)))
for act in bpy.data.actions:
    log("action %s frames %s" % (act.name, tuple(act.frame_range)))

os.makedirs(os.path.dirname(DST), exist_ok=True)
log("export " + DST)
bpy.ops.export_scene.fbx(
    filepath=DST,
    use_selection=False,
    object_types={"ARMATURE", "MESH", "EMPTY"},
    use_mesh_modifiers=True,
    mesh_smooth_type="FACE",
    use_tspace=True,
    use_triangles=True,
    add_leaf_bones=False,
    bake_anim=True,
    bake_anim_use_all_bones=True,
    bake_anim_use_nla_strips=False,
    bake_anim_use_all_actions=True,
    path_mode="AUTO",
    embed_textures=False,
    axis_forward="-Z",
    axis_up="Y",
)
log("exported_size %d" % (os.path.getsize(DST) if os.path.isfile(DST) else -1))
log("DONE")
