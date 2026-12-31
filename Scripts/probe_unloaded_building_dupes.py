# -*- coding: utf-8 -*-
"""Read-only analysis of loaded/unloaded building models and same-coordinate duplicates."""
import json
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_unloaded_building_dupes.txt"
JSON_OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_unloaded_building_dupes.json"
ROUND = 0  # 1 cm grid after rounding to integer cm


def log(msg):
    unreal.log("PROBE_BLDG_DUP " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def desc_label(desc):
    for name in ("label", "actor_label"):
        try:
            value = getattr(desc, name)
            if value:
                return str(value)
        except Exception:
            pass
        try:
            value = desc.get_editor_property(name)
            if value:
                return str(value)
        except Exception:
            pass
    return ""


def desc_class(desc):
    native = getattr(desc, "native_class", None)
    if native is None:
        try:
            native = desc.get_editor_property("native_class")
        except Exception:
            native = None
    if native is None:
        return ""
    try:
        return native.get_name()
    except Exception:
        return str(native)


def desc_guid(desc):
    for name in ("guid", "actor_guid"):
        try:
            value = getattr(desc, name)
            if value:
                return str(value)
        except Exception:
            pass
        try:
            value = desc.get_editor_property(name)
            if value:
                return str(value)
        except Exception:
            pass
    return ""


def desc_package(desc):
    for name in ("actor_package", "package", "actor_path"):
        try:
            value = getattr(desc, name)
            if value:
                return str(value)
        except Exception:
            pass
        try:
            value = desc.get_editor_property(name)
            if value:
                return str(value)
        except Exception:
            pass
    return ""


def bounds_info(desc):
    bounds = getattr(desc, "bounds", None)
    if bounds is None:
        try:
            bounds = desc.get_editor_property("bounds")
        except Exception:
            bounds = None
    if bounds is None:
        return None
    try:
        mn = bounds.min
        mx = bounds.max
        cx = (mn.x + mx.x) * 0.5
        cy = (mn.y + mx.y) * 0.5
        cz = (mn.z + mx.z) * 0.5
        sx = abs(mx.x - mn.x)
        sy = abs(mx.y - mn.y)
        sz = abs(mx.z - mn.z)
        return {
            "cx": cx,
            "cy": cy,
            "cz": cz,
            "sx": sx,
            "sy": sy,
            "sz": sz,
            "minz": mn.z,
        }
    except Exception:
        return None


def loc_key(info, digits=0):
    if info is None:
        return None
    if digits <= 0:
        return "%d,%d,%d" % (round(info["cx"]), round(info["cy"]), round(info["cz"]))
    fmt = "%%.%df,%%.%df,%%.%df" % (digits, digits, digits)
    return fmt % (info["cx"], info["cy"], info["cz"])


def xy_key(info):
    if info is None:
        return None
    return "%d,%d" % (round(info["cx"]), round(info["cy"]))


def is_shape_label(label):
    return label.startswith("Shape")


def is_root_label(label):
    return label.endswith("_Root")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

loaded_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
loaded_guids = set()
loaded_shape_mesh = 0
loaded_shape_root = 0
for actor in loaded_actors:
    try:
        guid = str(actor.get_editor_property("actor_guid"))
        loaded_guids.add(guid)
    except Exception:
        try:
            loaded_guids.add(str(actor.get_actor_guid()))
        except Exception:
            pass
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
    except Exception:
        continue
    if is_shape_label(label) and not is_root_label(label) and cls == "StaticMeshActor":
        loaded_shape_mesh += 1
    elif is_shape_label(label) and is_root_label(label):
        loaded_shape_root += 1

log("loaded_actors %d loaded_shape_mesh %d loaded_shape_root %d" % (
    len(loaded_actors), loaded_shape_mesh, loaded_shape_root
))

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
log("descs %d" % len(descs))

if descs:
    sample = descs[0]
    names = [n for n in dir(sample) if not n.startswith("_")]
    log("desc_attrs " + ",".join(names[:80]))

shape_mesh = []
shape_root = []
other_static = []
class_counts = {}
no_bounds = 0

for desc in descs:
    label = desc_label(desc)
    cls = desc_class(desc)
    class_counts[cls] = class_counts.get(cls, 0) + 1
    info = bounds_info(desc)
    if info is None:
        no_bounds += 1
    guid = desc_guid(desc)
    loaded = guid in loaded_guids if guid else False
    # guid format may differ; also treat currently loaded labels later
    row = {
        "label": label,
        "cls": cls,
        "guid": guid,
        "pkg": desc_package(desc),
        "loaded": loaded,
        "info": info,
    }
    if is_shape_label(label) and is_root_label(label):
        shape_root.append(row)
    elif is_shape_label(label) and cls == "StaticMeshActor":
        shape_mesh.append(row)
    elif cls == "StaticMeshActor":
        other_static.append(row)

log("class_counts " + json.dumps(class_counts, ensure_ascii=False, sort_keys=True))
log("shape_mesh %d shape_root %d other_static %d no_bounds %d" % (
    len(shape_mesh), len(shape_root), len(other_static), no_bounds
))

# Loaded detection fallback: match currently loaded actor labels+class if guid mismatch
loaded_shape_labels = set()
for actor in loaded_actors:
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
    except Exception:
        continue
    if is_shape_label(label):
        loaded_shape_labels.add((cls, label))

guid_loaded_mesh = sum(1 for r in shape_mesh if r["loaded"])
log("guid_loaded_shape_mesh %d loaded_shape_labels %d" % (guid_loaded_mesh, len(loaded_shape_labels)))

# If guid matching failed, mark loaded by whether actor object exists is unavailable for unloaded.
# Use currently loaded actor locations as a second signal.
loaded_mesh_keys = set()
for actor in loaded_actors:
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
        if not (is_shape_label(label) and cls == "StaticMeshActor" and not is_root_label(label)):
            continue
        loc = actor.get_actor_location()
        loaded_mesh_keys.add("%s|%d,%d,%d" % (label, round(loc.x), round(loc.y), round(loc.z)))
    except Exception:
        continue


def mesh_loaded(row):
    if row["loaded"]:
        return True
    info = row["info"]
    if info is None:
        return ("StaticMeshActor", row["label"]) in loaded_shape_labels
    key = "%s|%d,%d,%d" % (row["label"], round(info["cx"]), round(info["cy"]), round(info["cz"]))
    if key in loaded_mesh_keys:
        return True
    return ("StaticMeshActor", row["label"]) in loaded_shape_labels


unloaded_mesh = [r for r in shape_mesh if not mesh_loaded(r)]
loaded_mesh = [r for r in shape_mesh if mesh_loaded(r)]
log("shape_mesh_loaded %d shape_mesh_unloaded %d" % (len(loaded_mesh), len(unloaded_mesh)))

# Spatial buckets for mesh centers
near = far = originish = 0
for row in shape_mesh:
    info = row["info"]
    if info is None:
        continue
    if abs(info["cx"]) < 100.0 and abs(info["cy"]) < 100.0:
        originish += 1
    elif abs(info["cx"]) < 2000000.0 and abs(info["cy"]) < 2000000.0:
        near += 1
    else:
        far += 1
log("mesh_near_20km %d mesh_far %d mesh_originish %d" % (near, far, originish))

# Duplicate groups among ALL shape meshes, and among unloaded meshes
def group_dups(rows, key_fn):
    groups = {}
    missing = 0
    for row in rows:
        key = key_fn(row)
        if key is None:
            missing += 1
            continue
        groups.setdefault(key, []).append(row)
    dups = {k: v for k, v in groups.items() if len(v) > 1}
    return groups, dups, missing


def xyz_of(row):
    return loc_key(row["info"], 0)


def xy_of(row):
    return xy_key(row["info"])


all_xyz_groups, all_xyz_dups, all_xyz_missing = group_dups(shape_mesh, xyz_of)
all_xy_groups, all_xy_dups, all_xy_missing = group_dups(shape_mesh, xy_of)
un_xyz_groups, un_xyz_dups, un_xyz_missing = group_dups(unloaded_mesh, xyz_of)
un_xy_groups, un_xy_dups, un_xy_missing = group_dups(unloaded_mesh, xy_of)

log("all_mesh unique_xyz %d dup_xyz_groups %d actors_in_dup_xyz %d missing_bounds %d" % (
    len(all_xyz_groups), len(all_xyz_dups), sum(len(v) for v in all_xyz_dups.values()), all_xyz_missing
))
log("all_mesh unique_xy %d dup_xy_groups %d actors_in_dup_xy %d missing_bounds %d" % (
    len(all_xy_groups), len(all_xy_dups), sum(len(v) for v in all_xy_dups.values()), all_xy_missing
))
log("unloaded_mesh unique_xyz %d dup_xyz_groups %d actors_in_dup_xyz %d missing_bounds %d" % (
    len(un_xyz_groups), len(un_xyz_dups), sum(len(v) for v in un_xyz_dups.values()), un_xyz_missing
))
log("unloaded_mesh unique_xy %d dup_xy_groups %d actors_in_dup_xy %d missing_bounds %d" % (
    len(un_xy_groups), len(un_xy_dups), sum(len(v) for v in un_xy_dups.values()), un_xy_missing
))

# Cross: unloaded mesh sharing xyz with a loaded mesh
loaded_xyz = set(xyz_of(r) for r in loaded_mesh if xyz_of(r))
unloaded_overlap_loaded = [r for r in unloaded_mesh if xyz_of(r) in loaded_xyz]
log("unloaded_mesh_same_xyz_as_loaded %d" % len(unloaded_overlap_loaded))

# Label duplicates
label_groups = {}
for row in shape_mesh:
    label_groups.setdefault(row["label"], []).append(row)
dup_labels = {k: v for k, v in label_groups.items() if len(v) > 1}
log("dup_mesh_label_groups %d actors %d" % (len(dup_labels), sum(len(v) for v in dup_labels.values())))

# Root/mesh pairing by xyz: expected Datasmith pair is 1 root + 1 mesh
root_xyz = {}
for row in shape_root:
    key = xyz_of(row)
    if key:
        root_xyz.setdefault(key, []).append(row)
pair_root_mesh = 0
mesh_without_root = 0
for row in shape_mesh:
    key = xyz_of(row)
    if key and key in root_xyz:
        pair_root_mesh += 1
    else:
        mesh_without_root += 1
log("mesh_with_root_same_xyz %d mesh_without_root_same_xyz %d" % (pair_root_mesh, mesh_without_root))

# Size of duplicate groups
from collections import Counter
size_hist = Counter(len(v) for v in all_xyz_dups.values())
log("dup_xyz_group_size_hist " + json.dumps({str(k): size_hist[k] for k in sorted(size_hist)}))
xy_size_hist = Counter(len(v) for v in all_xy_dups.values())
log("dup_xy_group_size_hist " + json.dumps({str(k): size_hist[k] for k in sorted(xy_size_hist)}))

# Samples
shown = 0
for key, group in sorted(all_xyz_dups.items(), key=lambda kv: -len(kv[1])):
    labels = ",".join("%s/%s" % (r["cls"], r["label"]) for r in group[:6])
    log("xyz_dup %d @%s %s" % (len(group), key, labels))
    shown += 1
    if shown >= 20:
        break

shown = 0
for key, group in sorted(all_xy_dups.items(), key=lambda kv: -len(kv[1])):
    labels = ",".join(r["label"] for r in group[:6])
    zs = ",".join("%.0f" % r["info"]["cz"] for r in group[:6] if r["info"])
    log("xy_dup %d @%s z=%s labels=%s" % (len(group), key, zs, labels))
    shown += 1
    if shown >= 12:
        break

shown = 0
for label, group in sorted(dup_labels.items(), key=lambda kv: -len(kv[1])):
    keys = ",".join(xyz_of(r) or "?" for r in group[:4])
    log("label_dup %d %s @%s" % (len(group), label, keys))
    shown += 1
    if shown >= 12:
        break

# How many extra meshes would be deleted if keep one mesh per xyz
delete_if_keep_one_xyz = sum(len(v) - 1 for v in all_xyz_dups.values())
delete_if_keep_one_xy = sum(len(v) - 1 for v in all_xy_dups.values())
log("would_delete_keep_one_per_xyz %d remain_mesh %d" % (
    delete_if_keep_one_xyz, len(shape_mesh) - delete_if_keep_one_xyz
))
log("would_delete_keep_one_per_xy %d remain_mesh %d" % (
    delete_if_keep_one_xy, len(shape_mesh) - delete_if_keep_one_xy
))

# Unloaded subset extras
un_delete_xyz = sum(len(v) - 1 for v in un_xyz_dups.values())
log("unloaded_would_delete_keep_one_per_xyz %d" % un_delete_xyz)

summary = {
    "descs": len(descs),
    "loaded_actors": len(loaded_actors),
    "shape_mesh": len(shape_mesh),
    "shape_root": len(shape_root),
    "shape_mesh_loaded": len(loaded_mesh),
    "shape_mesh_unloaded": len(unloaded_mesh),
    "dup_xyz_groups": len(all_xyz_dups),
    "dup_xy_groups": len(all_xy_dups),
    "would_delete_keep_one_per_xyz": delete_if_keep_one_xyz,
    "would_delete_keep_one_per_xy": delete_if_keep_one_xy,
    "unloaded_overlap_loaded_xyz": len(unloaded_overlap_loaded),
    "dup_mesh_label_groups": len(dup_labels),
    "mesh_near_20km": near,
    "mesh_far": far,
}
with open(JSON_OUT, "w", encoding="utf-8") as handle:
    json.dump(summary, handle, ensure_ascii=False, indent=2)
log("DONE")
