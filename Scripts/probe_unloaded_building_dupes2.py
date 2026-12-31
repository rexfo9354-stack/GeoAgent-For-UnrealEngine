# -*- coding: utf-8 -*-
"""Second-pass analysis: pair overlapping building copies and inspect package times."""
import json
import os
from collections import Counter, defaultdict
from datetime import datetime

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_unloaded_building_dupes2.txt"
CONTENT = r"D:\UrealEngie\gameBaseFatapro\Content"


def log(msg):
    unreal.log("PROBE_BLDG_DUP2 " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def desc_label(desc):
    try:
        return str(desc.label or "")
    except Exception:
        return ""


def desc_class(desc):
    native = getattr(desc, "native_class", None)
    try:
        return native.get_name() if native else ""
    except Exception:
        return str(native or "")


def desc_guid(desc):
    try:
        return str(desc.guid)
    except Exception:
        return ""


def desc_package(desc):
    try:
        return str(desc.actor_package or "")
    except Exception:
        return ""


def bounds_info(desc):
    bounds = desc.bounds
    mn = bounds.min
    mx = bounds.max
    return {
        "cx": (mn.x + mx.x) * 0.5,
        "cy": (mn.y + mx.y) * 0.5,
        "cz": (mn.z + mx.z) * 0.5,
        "sx": abs(mx.x - mn.x),
        "sy": abs(mx.y - mn.y),
        "sz": abs(mx.z - mn.z),
        "minx": mn.x,
        "miny": mn.y,
        "minz": mn.z,
        "maxx": mx.x,
        "maxy": mx.y,
        "maxz": mx.z,
    }


def xyz_key(info):
    return "%d,%d,%d" % (round(info["cx"]), round(info["cy"]), round(info["cz"]))


def package_file(package_name):
    text = str(package_name).strip().strip("'\"")
    if text.lower().startswith("package "):
        text = text.split(" ", 1)[1].strip()
    if not text.startswith("/Game/"):
        return ""
    relative = text[len("/Game/"):]
    return os.path.join(CONTENT, relative.replace("/", os.sep) + ".uasset")


def file_info(package_name):
    path = package_file(package_name)
    if not path or not os.path.isfile(path):
        return None
    st = os.stat(path)
    return {
        "path": path,
        "size": st.st_size,
        "mtime": datetime.fromtimestamp(st.st_mtime).strftime("%Y-%m-%d %H:%M:%S"),
        "mtime_ts": st.st_mtime,
        "day": datetime.fromtimestamp(st.st_mtime).strftime("%Y-%m-%d"),
    }


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
log("descs %d" % len(descs))

meshes = []
roots = []
for desc in descs:
    label = desc_label(desc)
    cls = desc_class(desc)
    if not label.startswith("Shape"):
        continue
    info = bounds_info(desc)
    pkg = desc_package(desc)
    row = {
        "label": label,
        "cls": cls,
        "guid": desc_guid(desc),
        "pkg": pkg,
        "info": info,
        "file": file_info(pkg),
    }
    if label.endswith("_Root") or cls == "Actor":
        roots.append(row)
    elif cls == "StaticMeshActor":
        meshes.append(row)

log("meshes %d roots %d" % (len(meshes), len(roots)))

mesh_days = Counter((r["file"]["day"] if r["file"] else "missing") for r in meshes)
root_days = Counter((r["file"]["day"] if r["file"] else "missing") for r in roots)
log("mesh_days " + json.dumps(mesh_days, ensure_ascii=False, sort_keys=True))
log("root_days " + json.dumps(root_days, ensure_ascii=False, sort_keys=True))

mesh_mtime = Counter((r["file"]["mtime"][:16] if r["file"] else "missing") for r in meshes)
top_mesh_mtime = mesh_mtime.most_common(12)
log("mesh_mtime_top " + json.dumps(top_mesh_mtime, ensure_ascii=False))
root_mtime = Counter((r["file"]["mtime"][:16] if r["file"] else "missing") for r in roots)
log("root_mtime_top " + json.dumps(root_mtime.most_common(12), ensure_ascii=False))

# Root bounds uniqueness
root_xyz = defaultdict(list)
root_min = defaultdict(list)
for row in roots:
    info = row["info"]
    root_xyz[xyz_key(info)].append(row)
    root_min["%d,%d,%d" % (round(info["minx"]), round(info["miny"]), round(info["minz"]))].append(row)
root_xyz_dups = {k: v for k, v in root_xyz.items() if len(v) > 1}
root_min_dups = {k: v for k, v in root_min.items() if len(v) > 1}
log("root unique_center %d dup_center_groups %d actors_in_dup %d" % (
    len(root_xyz), len(root_xyz_dups), sum(len(v) for v in root_xyz_dups.values())
))
log("root unique_min %d dup_min_groups %d actors_in_dup %d" % (
    len(root_min), len(root_min_dups), sum(len(v) for v in root_min_dups.values())
))
root_size_hist = Counter(len(v) for v in root_xyz_dups.values())
log("root_dup_center_size_hist " + json.dumps({str(k): root_size_hist[k] for k in sorted(root_size_hist)}))

# Mesh duplicate groups: compare bounds size and package day
mesh_groups = defaultdict(list)
for row in meshes:
    mesh_groups[xyz_key(row["info"])].append(row)

same_size = 0
diff_size = 0
same_label = 0
diff_label = 0
day_pair = Counter()
keep_newer_possible = 0
samples = 0
for key, group in mesh_groups.items():
    if len(group) < 2:
        continue
    sizes = set(
        (round(r["info"]["sx"]), round(r["info"]["sy"]), round(r["info"]["sz"]))
        for r in group
    )
    labels = set(r["label"] for r in group)
    days = tuple(sorted((r["file"]["day"] if r["file"] else "missing") for r in group))
    day_pair[days] += 1
    if len(sizes) == 1:
        same_size += 1
    else:
        diff_size += 1
        if samples < 8:
            log("diff_size @%s sizes=%s labels=%s" % (key, list(sizes)[:6], list(labels)[:6]))
            samples += 1
    if len(labels) == 1:
        same_label += 1
    else:
        diff_label += 1
    files = [r["file"] for r in group if r["file"]]
    if len(files) == len(group) and len(set(f["mtime_ts"] for f in files)) > 1:
        keep_newer_possible += 1

log("dup_groups same_bounds_size %d diff_bounds_size %d" % (same_size, diff_size))
log("dup_groups same_label %d diff_label %d" % (same_label, diff_label))
log("dup_groups keep_newer_possible %d" % keep_newer_possible)
log("dup_day_pairs " + json.dumps(
    [{"days": list(k), "groups": v} for k, v in day_pair.most_common(20)],
    ensure_ascii=False,
))

# Label index ranges
def shape_index(label):
    text = label
    if text.endswith("_Root"):
        text = text[:-5]
    if text == "Shape":
        return 0
    if text.startswith("Shape_"):
        try:
            return int(text.split("_", 1)[1])
        except Exception:
            return -1
    return -1

mesh_idx = [shape_index(r["label"]) for r in meshes]
root_idx = [shape_index(r["label"]) for r in roots]
log("mesh_index min %d max %d unique %d" % (min(mesh_idx), max(mesh_idx), len(set(mesh_idx))))
log("root_index min %d max %d unique %d" % (min(root_idx), max(root_idx), len(set(root_idx))))

# Two spatial copies? Use mesh bounds min z histogram
z_hist = Counter(int(round(r["info"]["cz"] / 100.0) * 100) for r in meshes)
log("mesh_cz_100cm_top " + json.dumps(z_hist.most_common(10)))

# Sample one duplicate pair packages
shown = 0
for key, group in mesh_groups.items():
    if len(group) != 2:
        continue
    a, b = group
    log("pair @%s %s %s | %s %s sizeA=%d/%d/%d sizeB=%d/%d/%d" % (
        key,
        a["label"],
        a["file"]["mtime"] if a["file"] else "nofile",
        b["label"],
        b["file"]["mtime"] if b["file"] else "nofile",
        round(a["info"]["sx"]), round(a["info"]["sy"]), round(a["info"]["sz"]),
        round(b["info"]["sx"]), round(b["info"]["sy"]), round(b["info"]["sz"]),
    ))
    shown += 1
    if shown >= 8:
        break

# Offset between same labels
label_groups = defaultdict(list)
for row in meshes:
    label_groups[row["label"]].append(row)
offset_hist = Counter()
for label, group in label_groups.items():
    if len(group) != 2:
        continue
    a, b = group[0]["info"], group[1]["info"]
    dx = round(a["cx"] - b["cx"])
    dy = round(a["cy"] - b["cy"])
    dz = round(a["cz"] - b["cz"])
    # normalize sign
    if dx < 0 or (dx == 0 and dy < 0):
        dx, dy, dz = -dx, -dy, -dz
    offset_hist["%d,%d,%d" % (dx, dy, dz)] += 1
log("same_label_offset_top " + json.dumps(offset_hist.most_common(8), ensure_ascii=False))

log("DONE")
