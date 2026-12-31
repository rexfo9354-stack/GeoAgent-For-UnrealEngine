# -*- coding: utf-8 -*-
"""Verify remaining building models after same-coordinate dedupe."""
import json
from collections import Counter, defaultdict

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\verify_building_dedupe.txt"


def log(msg):
    unreal.log("VERIFY_DEDUPE " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def bounds_center(desc):
    bounds = desc.bounds
    mn = bounds.min
    mx = bounds.max
    return (
        (mn.x + mx.x) * 0.5,
        (mn.y + mx.y) * 0.5,
        (mn.z + mx.z) * 0.5,
    )


def xyz_key(center):
    return "%d,%d,%d" % (round(center[0]), round(center[1]), round(center[2]))


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

loaded = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
log("loaded_actors %d" % len(loaded))

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
log("descs %d" % len(descs))

meshes = []
roots = []
for desc in descs:
    label = str(desc.label or "")
    cls = desc.native_class.get_name() if desc.native_class else ""
    if not label.startswith("Shape"):
        continue
    center = bounds_center(desc)
    row = {"label": label, "cls": cls, "center": center, "key": xyz_key(center)}
    if label.endswith("_Root") or cls == "Actor":
        roots.append(row)
    elif cls == "StaticMeshActor":
        meshes.append(row)

mesh_groups = defaultdict(list)
for row in meshes:
    mesh_groups[row["key"]].append(row)
root_groups = defaultdict(list)
for row in roots:
    root_groups[row["key"]].append(row)

mesh_dups = sum(1 for g in mesh_groups.values() if len(g) > 1)
root_dups = sum(1 for g in root_groups.values() if len(g) > 1)
log("meshes %d unique_xyz %d dup_groups %d" % (len(meshes), len(mesh_groups), mesh_dups))
log("roots %d unique_xyz %d dup_groups %d" % (len(roots), len(root_groups), root_dups))

label_groups = defaultdict(list)
for row in meshes:
    label_groups[row["label"]].append(row)
dup_labels = {k: v for k, v in label_groups.items() if len(v) > 1}
log("dup_mesh_labels %d" % len(dup_labels))

offset_hist = Counter()
for label, group in dup_labels.items():
    if len(group) != 2:
        offset_hist["count_%d" % len(group)] += 1
        continue
    a, b = group[0]["center"], group[1]["center"]
    dx = round(a[0] - b[0])
    dy = round(a[1] - b[1])
    dz = round(a[2] - b[2])
    if dx < 0 or (dx == 0 and dy < 0):
        dx, dy, dz = -dx, -dy, -dz
    offset_hist["%d,%d,%d" % (dx, dy, dz)] += 1
log("remaining_label_offset_top " + json.dumps(offset_hist.most_common(6), ensure_ascii=False))

z_hist = Counter(int(round(row["center"][2] / 100.0) * 100) for row in meshes)
log("mesh_cz_100cm_top " + json.dumps(z_hist.most_common(8)))
log("DONE")
