# -*- coding: utf-8 -*-
"""Add an armature to anirt1k.fbx and bake its four object actions to bones."""
import math
import os

import bpy
from mathutils import Vector

SRC = r"C:\Users\Admin\Desktop\anirtk\anirt1k.fbx"
DST = r"D:\UrealEngie\gameBaseFatapro\Saved\anirt1k_skeletal.fbx"
BLEND = r"D:\UrealEngie\gameBaseFatapro\Saved\anirt1k_skeletal.blend"
LOG = r"D:\UrealEngie\gameBaseFatapro\Saved\blender_bake_anirt1k_skeletal.txt"

SOURCE_FRAMES = (2, 3, 4, 5, 6)
OUTPUT_FRAMES = (0, 1, 2, 3, 4)
BODY_NAME = "polySurface4387"
BODY_JITTER_AMPLITUDE_CM = 0.02
BODY_JITTER_SEED = 20261223
ROTOR_NAMES = (
    "polySurface4387.001",
    "polySurface4387.002",
    "polySurface4387.003",
    "polySurface4387.004",
)
BONE_BY_ROTOR = {
    name: "rotor_%d" % (index + 1) for index, name in enumerate(ROTOR_NAMES)
}

lines = []


def log(msg):
    print(msg)
    lines.append(str(msg))
    with open(LOG, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


def evaluated_vertex_world(obj, vertex_index, depsgraph):
    eval_obj = obj.evaluated_get(depsgraph)
    mesh = eval_obj.to_mesh()
    try:
        return (eval_obj.matrix_world @ mesh.vertices[vertex_index].co).copy()
    finally:
        eval_obj.to_mesh_clear()


def main():
    log("begin")
    log("src %s exists=%s" % (SRC, os.path.isfile(SRC)))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=SRC, automatic_bone_orientation=False)

    scene = bpy.context.scene
    source_fps = scene.render.fps / max(scene.render.fps_base, 1.0)
    log("source_fps %s source_frames %s" % (source_fps, SOURCE_FRAMES))

    meshes = [obj for obj in bpy.data.objects if obj.type == "MESH"]
    rest_worlds = {obj.name: obj.matrix_world.copy() for obj in meshes}

    # The body has two dense, nearly coincident coplanar shells (about 436k
    # wedges each at z=2.7804 cm and z=2.7827 cm). UE's skeletal overlapping-
    # corner pass sorts corners only by world Z and compares every pair inside
    # a 0.00002 cm Z band, which is O(n^2) per flat shell and effectively hangs.
    # Add a deterministic, visually negligible Z jitter (<= 0.2 mm) per body
    # vertex before skinning so those shells are spread across ~6500 Z bands.
    # Rotor meshes are untouched so the authored animation remains exact.
    body = bpy.data.objects.get(BODY_NAME)
    if body is not None and body.type == "MESH":
        import random

        rng = random.Random(BODY_JITTER_SEED)
        world = rest_worlds[BODY_NAME]
        inverse_rotation = world.to_3x3().inverted()
        amplitude_m = BODY_JITTER_AMPLITUDE_CM * 0.01
        max_world_dz = 0.0
        for vertex in body.data.vertices:
            dz = rng.uniform(-amplitude_m, amplitude_m)
            delta = inverse_rotation @ Vector((0.0, 0.0, dz))
            vertex.co += delta
            max_world_dz = max(max_world_dz, abs(dz))
        body.data.update()
        bpy.context.view_layer.update()
        log("jittered %s verts=%d amp_cm=%.4f seed=%d max_world_dz_m=%.6f" % (
            BODY_NAME,
            len(body.data.vertices),
            BODY_JITTER_AMPLITUDE_CM,
            BODY_JITTER_SEED,
            max_world_dz,
        ))

    rest_positions = {
        obj.name: (obj.matrix_world @ obj.data.vertices[0].co).copy() for obj in meshes
    }
    log("meshes %d armatures %d actions %d" % (
        len(meshes),
        len([obj for obj in bpy.data.objects if obj.type == "ARMATURE"]),
        len(bpy.data.actions),
    ))

    rotors = []
    for name in ROTOR_NAMES:
        obj = bpy.data.objects.get(name)
        if obj is None:
            raise RuntimeError("missing rotor object %s" % name)
        animation = obj.animation_data
        if animation is None or animation.action is None:
            raise RuntimeError("rotor %s has no action" % name)

        sample_indices = [
            0,
            len(obj.data.vertices) // 2,
            len(obj.data.vertices) - 1,
        ]
        sample_rotations = []
        expected_positions = []
        for frame in SOURCE_FRAMES:
            scene.frame_set(frame)
            bpy.context.view_layer.update()
            sample_rotations.append(tuple(obj.rotation_euler))
            frame_matrix = obj.matrix_world.copy()
            expected_positions.append([
                frame_matrix @ obj.data.vertices[index].co
                for index in sample_indices
            ])

        rotors.append({
            "name": name,
            "bone": BONE_BY_ROTOR[name],
            "rest_world": rest_worlds[name],
            "action": animation.action.name,
            "sample_indices": sample_indices,
            "rotations": sample_rotations,
            "expected": expected_positions,
        })
        log("rotor %s -> %s action=%s frames=%s" % (
            name, BONE_BY_ROTOR[name], animation.action.name,
            tuple(animation.action.frame_range),
        ))

    # Build an armature in world space: root at the origin and one bone at each
    # rotor origin, with the bone's local Y axis matching the authored Y spin.
    arm_data = bpy.data.armatures.new("anirt1k_Skeleton")
    arm_obj = bpy.data.objects.new("anirt1k_Rig", arm_data)
    scene.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    arm_obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    root_bone = arm_data.edit_bones.new("root")
    root_bone.head = (0.0, 0.0, 0.0)
    root_bone.tail = (0.0, 0.0, 0.1)

    for rotor in rotors:
        head = rotor["rest_world"].translation.copy()
        spin_axis = (rotor["rest_world"].to_3x3() @ Vector((0.0, 1.0, 0.0))).normalized()
        bone = arm_data.edit_bones.new(rotor["bone"])
        bone.head = head
        bone.tail = head + spin_axis * 0.03
        bone.parent = root_bone
        bone.use_connect = False
        bone.roll = 0.0
        log("bone %s head=%s tail=%s spin_axis=%s" % (
            rotor["bone"],
            tuple(round(v, 5) for v in bone.head),
            tuple(round(v, 5) for v in bone.tail),
            tuple(round(v, 4) for v in spin_axis),
        ))
    bpy.ops.object.mode_set(mode="OBJECT")

    # Skin every mesh to the armature: animated propellers to their own bones,
    # all static body/pillar meshes to the root bone.
    for obj in meshes:
        world = rest_worlds[obj.name]
        obj.animation_data_clear()
        obj.parent = arm_obj
        obj.parent_type = "OBJECT"
        obj.matrix_parent_inverse = arm_obj.matrix_world.inverted()
        obj.matrix_world = world

        bone_name = BONE_BY_ROTOR.get(obj.name, "root")
        obj.vertex_groups.clear()
        group = obj.vertex_groups.new(name=bone_name)
        group.add(list(range(len(obj.data.vertices))), 1.0, "REPLACE")

        for modifier in list(obj.modifiers):
            if modifier.type == "ARMATURE":
                obj.modifiers.remove(modifier)
        modifier = obj.modifiers.new(name="Armature", type="ARMATURE")
        modifier.object = arm_obj
        modifier.use_vertex_groups = True
        log("skinned %s -> %s verts=%d" % (
            obj.name, bone_name, len(obj.data.vertices),
        ))
    bpy.context.view_layer.update()

    # Bake one armature action at 0..4 (the source was 2..6). This removes the
    # original start-frame offset and keeps a clean loop of 4 frames at 24 fps.
    arm_obj.animation_data_create()
    armature_action = bpy.data.actions.new("anirt1k_RotorSpin")
    arm_obj.animation_data.action = armature_action
    for rotor in rotors:
        pose_bone = arm_obj.pose.bones[rotor["bone"]]
        pose_bone.rotation_mode = "XYZ"
        for output_frame, source_rotation in zip(OUTPUT_FRAMES, rotor["rotations"]):
            pose_bone.rotation_euler = (0.0, source_rotation[1], 0.0)
            pose_bone.keyframe_insert(
                data_path="rotation_euler", index=1, frame=float(output_frame)
            )
        log("keyed %s y_deg=%s" % (
            rotor["bone"],
            tuple(round(math.degrees(rotation[1]), 3) for rotation in rotor["rotations"]),
        ))

    for fcurve in armature_action.fcurves:
        for keyframe in fcurve.keyframe_points:
            keyframe.interpolation = "LINEAR"
    log("action %s range=%s fcurves=%d" % (
        armature_action.name,
        tuple(armature_action.frame_range),
        len(armature_action.fcurves),
    ))

    for action in list(bpy.data.actions):
        if action != armature_action:
            bpy.data.actions.remove(action)

    scene.render.fps = 24
    scene.render.fps_base = 1.0
    scene.frame_start = OUTPUT_FRAMES[0]
    scene.frame_end = OUTPUT_FRAMES[-1]
    scene.frame_set(OUTPUT_FRAMES[0])
    bpy.context.view_layer.update()

    # Verify deformed vertex positions against the original object animation.
    depsgraph = bpy.context.evaluated_depsgraph_get()
    max_rotor_error = 0.0
    for rotor in rotors:
        obj = bpy.data.objects[rotor["name"]]
        for frame_index, output_frame in enumerate(OUTPUT_FRAMES):
            scene.frame_set(output_frame)
            depsgraph.update()
            for sample_index, vertex_index in enumerate(rotor["sample_indices"]):
                actual = evaluated_vertex_world(obj, vertex_index, depsgraph)
                expected = rotor["expected"][frame_index][sample_index]
                max_rotor_error = max(max_rotor_error, (actual - expected).length)
    log("rotor_vertex_max_error %.9f" % max_rotor_error)

    max_static_error = 0.0
    static_meshes = [obj for obj in meshes if obj.name not in ROTOR_NAMES]
    for obj in static_meshes:
        for frame in OUTPUT_FRAMES:
            scene.frame_set(frame)
            depsgraph.update()
            actual = evaluated_vertex_world(obj, 0, depsgraph)
            max_static_error = max(max_static_error, (actual - rest_positions[obj.name]).length)
    log("static_vertex_max_error %.9f" % max_static_error)

    log("bone_count %d meshes %d actions %d" % (
        len(arm_data.bones), len(meshes), len(bpy.data.actions),
    ))
    scene.frame_set(2)
    bpy.context.view_layer.update()

    os.makedirs(os.path.dirname(DST), exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=BLEND)
    log("saved_blend %s" % BLEND)

    bpy.ops.export_scene.fbx(
        filepath=DST,
        use_selection=False,
        object_types={"ARMATURE", "MESH"},
        use_mesh_modifiers=True,
        mesh_smooth_type="FACE",
        use_tspace=True,
        add_leaf_bones=False,
        bake_anim=True,
        bake_anim_use_all_bones=True,
        bake_anim_use_nla_strips=False,
        bake_anim_use_all_actions=True,
        bake_anim_force_startend_keying=True,
        bake_anim_step=1.0,
        bake_anim_simplify_factor=0.0,
        path_mode="AUTO",
        embed_textures=False,
        axis_forward="-Z",
        axis_up="Y",
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
    )
    log("exported %s size=%d" % (
        DST, os.path.getsize(DST) if os.path.isfile(DST) else -1,
    ))
    log("DONE")


try:
    main()
except Exception as exc:
    log("FAILED %s" % exc)
    raise
