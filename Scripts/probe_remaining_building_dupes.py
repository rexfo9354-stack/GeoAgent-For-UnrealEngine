# -*- coding: utf-8 -*-
"""Analyze remaining duplicate city buildings after same-coordinate cleanup."""
import json
import math
from collections import Counter, defaultdict

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_remaining_building_dupes.txt"
OFFSET = (90020.0, -88790.0, -24700.0)
SIZE_TOL = 2.0
POS_TOL = 50.0


def log(msg):
    unreal.log("REMAIN_DUP " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def bounds(desc):
    b = desc.bounds
    mn, mx = b.min, b.max
    return {
        "cx": (mn.x + mx.x) * 0.5,
        "cy": (mn.y + mx.y) * 0.5,
        "cz": (mn.z + mx.z) * 0.5,
        "sx": abs(mx.x - mn.x),
        "sy": abs(mx.y - mn.y),
        "sz": abs(mx.z - mn.z),
    }


def key_xyz(info, tol=1.0):
    return (
        int(round(info["cx"] / tol)),
        int(round(info["cy"] / tol)),
        int(round(info["cz"] / tol)),
    )


def dist_xyz(a, b):
    return math.sqrt((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 + (a[2] - b[2]) ** 2)


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))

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
    info = bounds(desc)
    row = {
        "label": label,
        "cls": cls,
        "guid": str(desc.guid),
        "pkg": str(desc.actor_package or ""),
        "info": info,
        "xyz": (info["cx"], info["cy"], info["cz"]),
    }
    if label.endswith("_Root") or cls == "Actor":
        roots.append(row)
    elif cls == "StaticMeshActor":
        meshes.append(row)

log("meshes %d roots %d" % (len(meshes), len(roots)))

high = [m for m in meshes if m["info"]["cz"] > -10000]
low = [m for m in meshes if m["info"]["cz"] <= -10000]
log("high_cluster %d low_cluster %d" % (len(high), len(low)))

# same label duplicates
by_label = defaultdict(list)
for m in meshes:
    by_label[m["label"]].append(m)
dup_labels = {k: v for k, v in by_label.items() if len(v) > 1}
log("unique_mesh_labels %d dup_label_groups %d" % (len(by_label), len(dup_labels)))
label_offset_ok = 0
label_offset_bad = 0
for label, group in dup_labels.items():
    if len(group) != 2:
        label_offset_bad += 1
        continue
    a, b = group[0]["xyz"], group[1]["xyz"]
    d1 = dist_xyz((a[0] + OFFSET[0], a[1] + OFFSET[1], a[2] + OFFSET[2]), b)
    d2 = dist_xyz((a[0] - OFFSET[0], a[1] - OFFSET[1], a[2] - OFFSET[2]), b)
    if min(d1, d2) <= POS_TOL:
        label_offset_ok += 1
    else:
        label_offset_bad += 1
log("dup_label_match_handle_offset %d dup_label_other %d" % (label_offset_ok, label_offset_bad))

# geometric offset duplicates: same size and position shifted by OFFSET
index = {}
for i, m in enumerate(meshes):
    index.setdefault(key_xyz(m["info"], 10.0), []).append(i)

geo_pairs = []
used = set()
for i, m in enumerate(meshes):
    if i in used:
        continue
    target = (
        m["info"]["cx"] + OFFSET[0],
        m["info"]["cy"] + OFFSET[1],
        m["info"]["cz"] + OFFSET[2],
    )
    # search nearby keys
    found = None
    base = key_xyz({"cx": target[0], "cy": target[1], "cz": target[2]}, 10.0)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                for j in index.get((base[0] + dx, base[1] + dy, base[2] + dz), []):
                    if j == i or j in used:
                        continue
                    n = meshes[j]
                    if dist_xyz(n["xyz"], target) > POS_TOL:
                        continue
                    if (
                        abs(n["info"]["sx"] - m["info"]["sx"]) > SIZE_TOL
                        or abs(n["info"]["sy"] - m["info"]["sy"]) > SIZE_TOL
                        or abs(n["info"]["sz"] - m["info"]["sz"]) > SIZE_TOL
                    ):
                        continue
                    found = j
                    break
                if found is not None:
                    break
            if found is not None:
                break
        if found is not None:
            break
    if found is not None:
        used.add(i)
        used.add(found)
        geo_pairs.append((i, found))

same_label_pairs = 0
diff_label_pairs = 0
for i, j in geo_pairs:
    if meshes[i]["label"] == meshes[j]["label"]:
        same_label_pairs += 1
    else:
        diff_label_pairs += 1
log("geo_offset_pairs %d same_label %d diff_label %d unpaired_meshes %d" % (
    len(geo_pairs), same_label_pairs, diff_label_pairs, len(meshes) - 2 * len(geo_pairs)
))

# If keep low cluster of each pair, how many deletes
keep_low_delete = 0
keep_high_delete = 0
for i, j in geo_pairs:
    a, b = meshes[i], meshes[j]
    # delete one of the pair
    keep_low_delete += 1
    keep_high_delete += 1
log("pair_delete_either_side %d" % len(geo_pairs))

# roots: same label dups and offset
root_by_label = defaultdict(list)
for r in roots:
    root_by_label[r["label"]].append(r)
dup_root_labels = sum(1 for v in root_by_label.values() if len(v) > 1)
log("unique_root_labels %d dup_root_label_groups %d" % (len(root_by_label), dup_root_labels))

# samples
shown = 0
for i, j in geo_pairs:
    a, b = meshes[i], meshes[j]
    log("pair %s @%.0f,%.0f,%.0f | %s @%.0f,%.0f,%.0f size %.0f/%.0f/%.0f" % (
        a["label"], a["xyz"][0], a["xyz"][1], a["xyz"][2],
        b["label"], b["xyz"][0], b["xyz"][1], b["xyz"][2],
        a["info"]["sx"], a["info"]["sy"], a["info"]["sz"],
    ))
    shown += 1
    if shown >= 8:
        break

# unpaired samples by cluster
unpaired_high = 0
unpaired_low = 0
for i, m in enumerate(meshes):
    if i in used:
        continue
    if m["info"]["cz"] > -10000:
        unpaired_high += 1
    else:
        unpaired_low += 1
log("unpaired_high %d unpaired_low %d" % (unpaired_high, unpaired_low))
log("DONE")
