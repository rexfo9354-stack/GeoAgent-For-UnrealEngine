# -*- coding: utf-8 -*-
"""Keep one unloaded building mesh/root per identical coordinates and delete extras."""
import json
import os
from collections import defaultdict
from datetime import datetime

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\dedupe_unloaded_buildings_status.txt"
DELETED_LIST = r"D:\UrealEngie\gameBaseFatapro\Saved\dedupe_unloaded_buildings_deleted.json"
CONTENT = r"D:\UrealEngie\gameBaseFatapro\Content"
LOAD_BATCH = 60
SAVE_EVERY = 300


def log(msg):
    unreal.log("DEDUPE_BLDG " + str(msg))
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


def file_mtime(package_name):
    path = package_file(package_name)
    if path and os.path.isfile(path):
        return os.path.getmtime(path)
    return 0.0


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
        pkg = desc_package(desc)
        row = {
            "label": label,
            "cls": cls,
            "guid": desc.guid,
            "pkg": pkg,
            "key": xyz_key(bounds_info(desc)),
            "mtime": file_mtime(pkg),
        }
        if label.endswith("_Root") or cls == "Actor":
            roots.append(row)
        elif cls == "StaticMeshActor":
            meshes.append(row)
    return descs, meshes, roots


def choose_deletes(rows):
    groups = defaultdict(list)
    for row in rows:
        groups[row["key"]].append(row)
    keep = []
    delete = []
    dup_groups = 0
    for key, group in groups.items():
        ordered = sorted(
            group,
            key=lambda r: (r["mtime"], r["label"], str(r["guid"])),
            reverse=True,
        )
        keep.append(ordered[0])
        if len(ordered) > 1:
            dup_groups += 1
            delete.extend(ordered[1:])
    return keep, delete, dup_groups, len(groups)


open(STATUS, "w", encoding="utf-8").write("")
log("begin %s" % datetime.now().strftime("%Y-%m-%d %H:%M:%S"))

descs, meshes, roots = collect_rows()
log("descs %d meshes %d roots %d" % (len(descs), len(meshes), len(roots)))

keep_meshes, del_meshes, mesh_dup_groups, mesh_unique = choose_deletes(meshes)
keep_roots, del_roots, root_dup_groups, root_unique = choose_deletes(roots)
log(
    "mesh unique %d dup_groups %d keep %d delete %d"
    % (mesh_unique, mesh_dup_groups, len(keep_meshes), len(del_meshes))
)
log(
    "root unique %d dup_groups %d keep %d delete %d"
    % (root_unique, root_dup_groups, len(keep_roots), len(del_roots))
)

targets = del_meshes + del_roots
log("targets %d" % len(targets))
with open(DELETED_LIST, "w", encoding="utf-8") as handle:
    json.dump(
        [
            {
                "label": row["label"],
                "cls": row["cls"],
                "pkg": row["pkg"],
                "key": row["key"],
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
            # fallback per actor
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

# Final verify
descs2, meshes2, roots2 = collect_rows()
_, del_meshes2, mesh_dup2, mesh_unique2 = choose_deletes(meshes2)
_, del_roots2, root_dup2, root_unique2 = choose_deletes(roots2)
log("after descs %d meshes %d roots %d" % (len(descs2), len(meshes2), len(roots2)))
log("after mesh unique %d dup_groups %d leftover_dups %d" % (
    mesh_unique2, mesh_dup2, len(del_meshes2)
))
log("after root unique %d dup_groups %d leftover_dups %d" % (
    root_unique2, root_dup2, len(del_roots2)
))
log("READY deleted %d missing %d failed %d" % (deleted, missing, failed))
