# -*- coding: utf-8 -*-
"""Verify remaining city buildings after offset duplicate deletion."""
from collections import defaultdict

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\verify_offset_building_dedupe.txt"
OFFSET = (90020.0, -88790.0, -24700.0)
POS_TOL = 50.0


def log(msg):
    unreal.log("VERIFY_OFFSET " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def bounds(desc):
    b = desc.bounds
    mn, mx = b.min, b.max
    return ((mn.x + mx.x) * 0.5, (mn.y + mx.y) * 0.5, (mn.z + mx.z) * 0.5)


def xyz_key(xyz):
    return "%d,%d,%d" % (round(xyz[0]), round(xyz[1]), round(xyz[2]))


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
meshes = []
roots = []
for desc in descs:
    label = str(desc.label or "")
    cls = desc.native_class.get_name() if desc.native_class else ""
    if not label.startswith("Shape"):
        continue
    xyz = bounds(desc)
    row = {"label": label, "xyz": xyz}
    if label.endswith("_Root") or cls == "Actor":
        roots.append(row)
    elif cls == "StaticMeshActor":
        meshes.append(row)

mesh_xyz = defaultdict(int)
root_xyz = defaultdict(int)
mesh_labels = defaultdict(int)
root_labels = defaultdict(int)
for mesh in meshes:
    mesh_xyz[xyz_key(mesh["xyz"])] += 1
    mesh_labels[mesh["label"]] += 1
for root in roots:
    root_xyz[xyz_key(root["xyz"])] += 1
    root_labels[root["label"]] += 1

high = sum(1 for mesh in meshes if mesh["xyz"][2] > -10000)
low = sum(1 for mesh in meshes if mesh["xyz"][2] <= -10000)

index = {}
for mesh in meshes:
    index.setdefault(xyz_key(mesh["xyz"]), []).append(mesh)

offset_hits = 0
for mesh in meshes:
    target = (
        mesh["xyz"][0] + OFFSET[0],
        mesh["xyz"][1] + OFFSET[1],
        mesh["xyz"][2] + OFFSET[2],
    )
    key = xyz_key(target)
    for other in index.get(key, []):
        dx = other["xyz"][0] - target[0]
        dy = other["xyz"][1] - target[1]
        dz = other["xyz"][2] - target[2]
        if (dx * dx + dy * dy + dz * dz) ** 0.5 <= POS_TOL:
            offset_hits += 1
            break

log("descs %d meshes %d roots %d" % (len(descs), len(meshes), len(roots)))
log("mesh unique_xyz %d dup_xyz %d" % (len(mesh_xyz), sum(1 for n in mesh_xyz.values() if n > 1)))
log("root unique_xyz %d dup_xyz %d" % (len(root_xyz), sum(1 for n in root_xyz.values() if n > 1)))
log("mesh unique_labels %d dup_labels %d" % (len(mesh_labels), sum(1 for n in mesh_labels.values() if n > 1)))
log("root unique_labels %d dup_labels %d" % (len(root_labels), sum(1 for n in root_labels.values() if n > 1)))
log("mesh_high %d mesh_low %d offset_pair_hits %d" % (high, low, offset_hits))
log("DONE")
