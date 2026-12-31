# -*- coding: utf-8 -*-
"""Verify the imported anirt1k SkeletalMesh, Skeleton and AnimSequence in UE."""
import math
import os

import unreal

OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\verify_anirt1k_ue.txt"
DISK = r"D:\UrealEngie\gameBaseFatapro\Content\CesiumData\drone2"
DEST = "/Game/CesiumData/drone2"

lines = []
failures = []


def log(msg):
    print("VERIFY_ANIRT1K " + str(msg))
    lines.append(str(msg))
    with open(OUT, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


def check(name, condition, detail=""):
    status = "PASS" if condition else "FAIL"
    log("%s %s %s" % (status, name, detail))
    if not condition:
        failures.append(name)
    return bool(condition)


def quat_angle_deg(a, b):
    dot = abs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w)
    dot = max(-1.0, min(1.0, dot))
    return math.degrees(2.0 * math.acos(dot))


def vec_str(v):
    return "(%.4f,%.4f,%.4f)" % (v.x, v.y, v.z)


def quat_str(q):
    return "(x=%.5f,y=%.5f,z=%.5f,w=%.5f)" % (q.x, q.y, q.z, q.w)


def rot_str(q):
    return quat_str(q)


open(OUT, "w", encoding="utf-8").write("")
log("begin")

for asset_name in ("anirt1k", "anirt1k_Skeleton", "anirt1k_RotorSpin"):
    disk_path = os.path.join(DISK, asset_name + ".uasset")
    exists = os.path.isfile(disk_path)
    size = os.path.getsize(disk_path) if exists else -1
    check("disk_" + asset_name, exists and size > 0, "size=%d" % size)

mesh = unreal.EditorAssetLibrary.load_asset(DEST + "/anirt1k")
skel = unreal.EditorAssetLibrary.load_asset(DEST + "/anirt1k_Skeleton")
anim = unreal.EditorAssetLibrary.load_asset(DEST + "/anirt1k_RotorSpin")
check("mesh_class", isinstance(mesh, unreal.SkeletalMesh),
      mesh.get_class().get_name() if mesh else "None")
check("skeleton_class", isinstance(skel, unreal.Skeleton),
      skel.get_class().get_name() if skel else "None")
check("anim_class", isinstance(anim, unreal.AnimSequence),
      anim.get_class().get_name() if anim else "None")

# SkeletalMesh -> Skeleton reference, bounds, materials.
try:
    mesh_skel = mesh.get_editor_property("skeleton")
    check("mesh_references_skeleton",
          mesh_skel is not None and mesh_skel.get_path_name().startswith(
              DEST + "/anirt1k_Skeleton"),
          mesh_skel.get_path_name() if mesh_skel else "None")
except Exception as exc:
    check("mesh_references_skeleton", False, str(exc))

try:
    bounds = mesh.get_bounds()
    origin = bounds.origin
    extent = bounds.box_extent
    log("mesh_bounds origin=%s extent=%s" % (vec_str(origin), vec_str(extent)))
    check("bounds_realistic_cm",
          5.0 <= extent.x <= 12.0 and 5.0 <= extent.y <= 12.0 and 1.5 <= extent.z <= 6.0,
          "extent=%s" % vec_str(extent))
    check("bounds_centered_near_origin",
          abs(origin.x) < 1.0 and abs(origin.y) < 1.0 and abs(origin.z) < 10.0,
          "origin=%s" % vec_str(origin))
except Exception as exc:
    check("mesh_bounds", False, str(exc))

try:
    materials = mesh.get_editor_property("materials")
    missing = []
    for material in materials:
        interface = material.get_editor_property("material_interface")
        if interface is None:
            missing.append(str(material.get_editor_property("material_slot_name")))
    check("material_slots_26", len(materials) == 26, "count=%d" % len(materials))
    check("materials_all_resolved", not missing, "missing=%s" % missing)
except Exception as exc:
    check("material_slots", False, str(exc))

# Skeleton bones from the reference pose.
ref_pose = skel.get_reference_pose()
bone_names = [str(n) for n in unreal.AnimPoseExtensions.get_bone_names(ref_pose)]
log("ref_bone_count %d names %s" % (len(bone_names), bone_names))
expected_core = ["root", "rotor_1", "rotor_2", "rotor_3", "rotor_4"]
check("skeleton_has_core_bones",
      all(name in bone_names for name in expected_core),
      "core=%s" % [name for name in expected_core if name in bone_names])
extra_bones = [name for name in bone_names if name not in expected_core]
log("extra_bones %s" % extra_bones)

ref_local = {}
ref_component = {}
for name in bone_names:
    try:
        local = unreal.AnimPoseExtensions.get_bone_pose(
            ref_pose, unreal.Name(name), unreal.AnimPoseSpaces.LOCAL)
    except Exception as exc:
        log("ref_local_err %s %s" % (name, exc))
        local = None
    try:
        component = unreal.AnimPoseExtensions.get_bone_pose(
            ref_pose, unreal.Name(name), unreal.AnimPoseSpaces.WORLD)
    except Exception as exc:
        log("ref_component_err %s %s" % (name, exc))
        component = None
    ref_local[name] = local
    ref_component[name] = component
    if local is not None:
        log("ref_local %s loc=%s rot=%s scale=%s" % (
            name, vec_str(local.translation), rot_str(local.rotation),
            vec_str(local.scale3d)))
    if component is not None:
        log("ref_component %s loc=%s rot=%s" % (
            name, vec_str(component.translation), rot_str(component.rotation)))

for rotor in expected_core[1:]:
    comp = ref_component.get(rotor)
    if comp is not None:
        check("ref_position_" + rotor,
              2.0 <= abs(comp.translation.x) <= 6.0
              and 2.0 <= abs(comp.translation.y) <= 6.0
              and 1.5 <= abs(comp.translation.z) <= 4.0,
              vec_str(comp.translation))

# AnimSequence frame/time data.
num_frames = unreal.AnimationLibrary.get_num_frames(anim)
num_keys = unreal.AnimationLibrary.get_num_keys(anim)
length = unreal.AnimationLibrary.get_sequence_length(anim)
rate_scale = unreal.AnimationLibrary.get_rate_scale(anim)
effective_fps = (num_frames / length) if length > 0 else 0.0
log("anim_timing frames=%d keys=%d length=%.9f rate_scale=%.6f effective_fps=%.6f" % (
    num_frames, num_keys, length, rate_scale, effective_fps))
check("anim_frames_4", num_frames == 4, "frames=%d" % num_frames)
check("anim_keys_5", num_keys == 5, "keys=%d" % num_keys)
check("anim_duration_4_over_24", abs(length - (4.0 / 24.0)) < 1e-4,
      "length=%.9f expected=%.9f" % (length, 4.0 / 24.0))
check("anim_effective_24fps", abs(effective_fps - 24.0) < 0.01,
      "effective_fps=%.6f" % effective_fps)
check("anim_rate_scale_1", abs(rate_scale - 1.0) < 1e-5, "rate_scale=%.6f" % rate_scale)

for frame in range(0, num_frames + 1):
    try:
        frame_time = unreal.AnimationLibrary.get_time_at_frame(anim, frame)
        expected_time = frame / 24.0
        log("frame_time frame=%d time=%.9f expected=%.9f" % (
            frame, frame_time, expected_time))
        check("frame_time_%d" % frame,
              abs(frame_time - expected_time) < 1e-4,
              "time=%.9f" % frame_time)
    except Exception as exc:
        check("frame_time_%d" % frame, False, str(exc))

try:
    anim_skel = anim.get_editor_property("skeleton")
    check("anim_references_skeleton",
          anim_skel is not None and anim_skel.get_path_name().startswith(
              DEST + "/anirt1k_Skeleton"),
          anim_skel.get_path_name() if anim_skel else "None")
except Exception as exc:
    log("anim_skeleton_prop %s" % exc)

tracks = [str(n) for n in unreal.AnimationLibrary.get_animation_track_names(anim)]
log("anim_track_count %d names %s" % (len(tracks), tracks))
for rotor in expected_core:
    check("track_" + rotor, rotor in tracks)

# Raw keys (if exposed for compressed bone tracks).
for track in tracks:
    try:
        pos, rot, scl = unreal.AnimationLibrary.get_raw_track_data(
            anim, unreal.Name(track))
        log("raw_track %s pos=%d rot=%d scl=%d" % (track, len(pos), len(rot), len(scl)))
        for index, quat in enumerate(rot):
            log("  raw_rot[%d] %s" % (index, quat_str(quat)))
    except Exception as exc:
        log("raw_track %s ERR %s" % (track, exc))

# Evaluate bone poses frame by frame (0..4) using the stored AnimSequence.
eval_names = list(expected_core)
if extra_bones:
    eval_names.extend(extra_bones)
pose_by_frame = {}
for frame in range(0, num_frames + 1):
    frame_poses = {}
    for name in eval_names:
        try:
            transform = unreal.AnimationLibrary.get_bone_pose_for_frame(
                anim, unreal.Name(name), frame, False)
            frame_poses[name] = transform
        except Exception as exc:
            log("eval_err frame=%d bone=%s %s" % (frame, name, exc))
    pose_by_frame[frame] = frame_poses
    parts = []
    for name in expected_core:
        transform = frame_poses.get(name)
        if transform is not None:
            parts.append("%s loc=%s rot=%s" % (
                name, vec_str(transform.translation), rot_str(transform.rotation)))
    log("pose_frame %d %s" % (frame, " | ".join(parts)))

base = pose_by_frame.get(0, {})
for rotor in expected_core[1:]:
    quats = []
    for frame in range(0, num_frames + 1):
        transform = pose_by_frame.get(frame, {}).get(rotor)
        quats.append(transform.rotation if transform is not None else None)
    if any(q is None for q in quats):
        check("anim_rotates_" + rotor, False, "missing frame pose")
        continue
    deltas = [quat_angle_deg(quats[0], q) for q in quats]
    total_motion = sum(
        quat_angle_deg(quats[i], quats[i + 1]) for i in range(len(quats) - 1)
    )
    log("rotor_motion %s deltas_from_frame0=%s step_sum=%.3fdeg per_key_rot=%s" % (
        rotor, ["%.3f" % d for d in deltas], total_motion,
        [quat_str(q) for q in quats]))
    check("anim_rotates_" + rotor,
          total_motion > 5.0 and all(d > 0.05 for d in deltas[1:]),
          "step_sum=%.3fdeg" % total_motion)

root_quats = []
for frame in range(0, num_frames + 1):
    transform = pose_by_frame.get(frame, {}).get("root")
    root_quats.append(transform.rotation if transform is not None else None)
if all(q is not None for q in root_quats):
    root_motion = max(quat_angle_deg(root_quats[0], q) for q in root_quats)
    log("root_rotation_max_delta %.6fdeg" % root_motion)
    check("root_static_rotation", root_motion < 0.01,
          "max_delta=%.6fdeg" % root_motion)
else:
    check("root_static_rotation", False, "missing pose")

# Raw bone-track arrays are not exposed for compressed-only sequences in
# UE 5.3 (they return empty arrays), so use the evaluated pose data above as
# the source of truth. Log unit-quaternion validity for evaluated poses.
for rotor in expected_core[1:]:
    norms = []
    for frame in range(0, num_frames + 1):
        transform = pose_by_frame.get(frame, {}).get(rotor)
        if transform is not None:
            q = transform.rotation
            norms.append(math.sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w))
    log("evaluated_quat_norms %s %s" % (rotor, ["%.5f" % n for n in norms]))
    check("evaluated_quat_unit_" + rotor,
          len(norms) == num_frames + 1 and all(abs(n - 1.0) < 1e-4 for n in norms),
          "count=%d" % len(norms))

if failures:
    log("VERIFY FAIL count=%d names=%s" % (len(failures), failures))
else:
    log("VERIFY PASS all checks")
log("done")
