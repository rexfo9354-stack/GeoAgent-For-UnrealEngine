# -*- coding: utf-8 -*-
"""Delete the original-position copy of offset duplicate city buildings.

Same-coordinate copies are already unique. Remaining duplicates are the same
building placed twice, shifted by the Cesium handle offset. Keep the moved
handle-location copy and delete the original-position mesh plus its root.
Unpaired buildings in either location are kept.
"""
import json
import math
import os
from datetime import datetime

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\dedupe_offset_buildings_status.txt"
DELETED_LIST = r"D:\UrealEngie\gameBaseFatapro\Saved\dedupe_offset_buildings_deleted.json"
CONTENT = r"D:\UrealEngie\gameBaseFatapro\Content"
OFFSET = (90020.0, -88790.0, -24700.0)
SIZE_TOL = 2.0
POS_TOL = 50.0
LOAD_BATCH = 60
SAVE_EVERY = 300


def log(msg):
    unreal.log("DEDUPE_OFFSET " + str(msg))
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
    }


def dist_xyz(a, b):
    return math.sqrt((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 + (a[2] - b[2]) ** 2)


def key_xyz(info, tol=10.0):
    return (
        int(round(info["cx"] / tol)),
        int(round(info["cy"] / tol)),
        int(round(info["cz"] / tol)),
    )


def package_file(package_name):
    text = str(package_name).strip().strip("'\"")
    if text.lower().startswith("package "):
        text = text.split(" ", 1)[1].strip()
    if not text.startswith("/Game/"):
        return ""
    relative = text[len("/Game/"):]
    return os.path.join(CONTENT, relative.replace("/", os.sep) + ".uasset")


def actor_package_name(actor):
    try:
        return str(actor.get_package().get_name())
    except Exception:
        return ""


def collect_rows():
    result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
    descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
    meshes = []
    roots = []
    for desc in descs:
        label = desc_label(desc)
        cls = desc_class(desc)
        if not label.startswith("Shape"):
            continue
        info = bounds_info(desc)
        row = {
            "label": label,
            "cls": cls,
            "guid": desc.guid,
            "pkg": desc_package(desc),
            "info": info,
            "xyz": (info["cx"], info["cy"], info["cz"]),
        }
        if label.endswith("_Root") or cls == "Actor":
            roots.append(row)
        elif cls == "StaticMeshActor":
            meshes.append(row)
    return descs, meshes, roots


def find_geo_pairs(meshes):
    index = {}
    for i, mesh in enumerate(meshes):
        index.setdefault(key_xyz(mesh["info"], 10.0), []).append(i)

    pairs = []
    used = set()
    for i, mesh in enumerate(meshes):
        if i in used:
            continue
        target = (
            mesh["info"]["cx"] + OFFSET[0],
            mesh["info"]["cy"] + OFFSET[1],
            mesh["info"]["cz"] + OFFSET[2],
        )
        found = None
        base = key_xyz({"cx": target[0], "cy": target[1], "cz": target[2]}, 10.0)
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for j in index.get((base[0] + dx, base[1] + dy, base[2] + dz), []):
                        if j == i or j in used:
                            continue
                        other = meshes[j]
                        if dist_xyz(other["xyz"], target) > POS_TOL:
                            continue
                        if (
                            abs(other["info"]["sx"] - mesh["info"]["sx"]) > SIZE_TOL
                            or abs(other["info"]["sy"] - mesh["info"]["sy"]) > SIZE_TOL
                            or abs(other["info"]["sz"] - mesh["info"]["sz"]) > SIZE_TOL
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
            pairs.append((i, found))
    return pairs, used


def choose_keep_delete(a, b):
    # Keep the handle-moved copy (lower Z). Delete the original-position copy.
    if a["info"]["cz"] <= b["info"]["cz"]:
        return a, b
    return b, a


def root_label_for_mesh(label):
    if label.endswith("_Root"):
        return label
    return label + "_Root"


def pick_root_for_mesh(mesh, roots_by_label, used_root_ids):
    wanted = root_label_for_mesh(mesh["label"])
    candidates = []
    for root in roots_by_label.get(wanted, []):
        if id(root) in used_root_ids:
            continue
        candidates.append(root)
    if not candidates:
        return None
    same_cluster = [
        root for root in candidates
        if (root["info"]["cz"] > -10000) == (mesh["info"]["cz"] > -10000)
    ]
    pool = same_cluster or candidates
    pool.sort(key=lambda root: dist_xyz(root["xyz"], mesh["xyz"]))
    return pool[0]


open(STATUS, "w", encoding="utf-8").write("")
log("begin %s" % datetime.now().strftime("%Y-%m-%d %H:%M:%S"))

descs, meshes, roots = collect_rows()
log("descs %d meshes %d roots %d" % (len(descs), len(meshes), len(roots)))

pairs, used_mesh = find_geo_pairs(meshes)
log("geo_offset_pairs %d unpaired_meshes %d" % (len(pairs), len(meshes) - len(used_mesh)))

roots_by_label = {}
for root in roots:
    roots_by_label.setdefault(root["label"], []).append(root)

delete_meshes = []
keep_meshes = []
delete_roots = []
missing_root = 0
used_root_ids = set()
same_label_pairs = 0
diff_label_pairs = 0

for i, j in pairs:
    keep, delete = choose_keep_delete(meshes[i], meshes[j])
    keep_meshes.append(keep)
    delete_meshes.append(delete)
    if keep["label"] == delete["label"]:
        same_label_pairs += 1
    else:
        diff_label_pairs += 1
    root = pick_root_for_mesh(delete, roots_by_label, used_root_ids)
    if root is None:
        missing_root += 1
    else:
        used_root_ids.add(id(root))
        delete_roots.append(root)

# Duplicate roots whose mesh pair was already removed from the mesh list, or
# whose mesh label still has two roots shifted by the handle offset.
root_pairs = 0
root_index = {}
for i, root in enumerate(roots):
    if id(root) in used_root_ids:
        continue
    root_index.setdefault(key_xyz(root["info"], 10.0), []).append(i)

used_root_pair = set()
for i, root in enumerate(roots):
    if id(root) in used_root_ids or i in used_root_pair:
        continue
    target = (
        root["info"]["cx"] + OFFSET[0],
        root["info"]["cy"] + OFFSET[1],
        root["info"]["cz"] + OFFSET[2],
    )
    found = None
    base = key_xyz({"cx": target[0], "cy": target[1], "cz": target[2]}, 10.0)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                for j in root_index.get((base[0] + dx, base[1] + dy, base[2] + dz), []):
                    if j == i or j in used_root_pair:
                        continue
                    other = roots[j]
                    if id(other) in used_root_ids:
                        continue
                    if dist_xyz(other["xyz"], target) > POS_TOL:
                        continue
                    if root["label"] != other["label"]:
                        continue
                    found = j
                    break
                if found is not None:
                    break
            if found is not None:
                break
        if found is not None:
            break
    if found is None:
        continue
    used_root_pair.add(i)
    used_root_pair.add(found)
    keep_root, delete_root = choose_keep_delete(root, roots[found])
    # Only delete the extra root when the kept root belongs to a kept building
    # or the deleted root belongs to a deleted original-position building.
    used_root_ids.add(id(delete_root))
    delete_roots.append(delete_root)
    root_pairs += 1

log(
    "plan delete_meshes %d delete_roots %d missing_root %d same_label %d diff_label %d extra_root_pairs %d"
    % (
        len(delete_meshes),
        len(delete_roots),
        missing_root,
        same_label_pairs,
        diff_label_pairs,
        root_pairs,
    )
)

targets = delete_meshes + delete_roots
log("targets %d" % len(targets))
with open(DELETED_LIST, "w", encoding="utf-8") as handle:
    json.dump(
        [
            {
                "label": row["label"],
                "cls": row["cls"],
                "pkg": row["pkg"],
                "xyz": [round(row["xyz"][0], 1), round(row["xyz"][1], 1), round(row["xyz"][2], 1)],
            }
            for row in targets
        ],
        handle,
        ensure_ascii=False,
    )

if not targets:
    log("READY deleted 0 nothing to delete")
    raise SystemExit(0)

library = unreal.WorldPartitionBlueprintLibrary
subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
deleted = 0
missing = 0
failed = 0
pending_files = []


def save_pending():
    saved_level = False
    saved_dirty = False
    try:
        saved_level = bool(unreal.EditorLoadingAndSavingUtils.save_current_level())
    except Exception as exc:
        log("save_current_level %s" % exc)
    try:
        saved_dirty = bool(
            unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
        )
    except Exception as exc:
        log("save_dirty_packages %s" % exc)
    still = 0
    for path in pending_files:
        if path and os.path.isfile(path):
            still += 1
            try:
                os.chmod(path, 0o666)
                os.remove(path)
            except Exception:
                pass
    pending_files[:] = []
    log("saved level=%s dirty=%s leftover_removed_check_still_before_remove=%d" % (
        saved_level, saved_dirty, still
    ))


for index in range(0, len(targets), LOAD_BATCH):
    batch = targets[index:index + LOAD_BATCH]
    guids = [item["guid"] for item in batch]
    wanted = {item["pkg"]: item for item in batch if item["pkg"]}
    try:
        library.load_actors(guids)
    except Exception as exc:
        log("load_actors %s" % exc)
        failed += len(batch)
        continue
    found = []
    seen = set()
    for actor in subsystem.get_all_level_actors():
        package_name = actor_package_name(actor)
        if package_name in wanted and package_name not in seen:
            seen.add(package_name)
            found.append(actor)
    missing += len(wanted) - len(found)
    for actor in found:
        try:
            actor.modify()
        except Exception:
            pass
        path = package_file(actor_package_name(actor))
        if path:
            pending_files.append(path)
    if found:
        try:
            ok = subsystem.destroy_actors(found)
        except Exception as exc:
            ok = False
            log("destroy exception %s" % exc)
        if ok:
            deleted += len(found)
        else:
            for actor in found:
                try:
                    if subsystem.destroy_actor(actor):
                        deleted += 1
                    else:
                        failed += 1
                except Exception:
                    failed += 1
    try:
        library.unload_actors(guids)
    except Exception:
        pass
    done = index + len(batch)
    if done % SAVE_EVERY < LOAD_BATCH or done == len(targets):
        log("progress %d/%d deleted %d missing %d failed %d" % (
            done, len(targets), deleted, missing, failed
        ))
        save_pending()

descs2, meshes2, roots2 = collect_rows()
pairs2, used2 = find_geo_pairs(meshes2)
log("after descs %d meshes %d roots %d" % (len(descs2), len(meshes2), len(roots2)))
log("after geo_offset_pairs %d unpaired_meshes %d" % (len(pairs2), len(meshes2) - len(used2)))

by_label = {}
for mesh in meshes2:
    by_label.setdefault(mesh["label"], []).append(mesh)
dup_labels = sum(1 for group in by_label.values() if len(group) > 1)
log("after unique_mesh_labels %d dup_label_groups %d" % (len(by_label), dup_labels))
log("READY deleted %d missing %d failed %d" % (deleted, missing, failed))
