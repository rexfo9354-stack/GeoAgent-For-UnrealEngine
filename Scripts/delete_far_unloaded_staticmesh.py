# -*- coding: utf-8 -*-
"""Delete unloaded StaticMeshActors whose bounds sit more than 20 km from the origin.

Actors currently loaded, and any StaticMeshActor inside that radius, are left in place.
The external actor package is removed by saving the level after the actor is destroyed.
"""
import os
import unreal

OUT = r"D:/UrealEngie/gameBaseFatapro/Saved/delete_far_meshes.txt"
CONTENT = r"D:/UrealEngie/gameBaseFatapro/Content"
NEAR_CM = 2000000.0
LOAD_BATCH = 80
SAVE_EVERY = 400
lines = []


def log(msg):
    lines.append(str(msg))
    unreal.log("DELFAR " + str(msg))


def flush():
    open(OUT, "w", encoding="utf-8").write("\n".join(lines))


def norm_pkg(value):
    text = str(value).strip().strip("'\"")
    if text.lower().startswith("package "):
        text = text.split(" ", 1)[1].strip()
    return text


def class_name(desc):
    native = getattr(desc, "native_class", None)
    if native is not None:
        try:
            return native.get_name()
        except Exception:
            return str(native)
    return ""


def center_of(desc):
    bounds = getattr(desc, "bounds", None)
    if bounds is None:
        return None
    try:
        return (bounds.min + bounds.max) * 0.5
    except Exception:
        return None


def is_far(desc):
    bounds = getattr(desc, "bounds", None)
    center = center_of(desc)
    if bounds is None or center is None:
        return False
    try:
        tiny = (
            abs(bounds.max.x - bounds.min.x) < 1.0
            and abs(bounds.max.y - bounds.min.y) < 1.0
            and abs(bounds.max.z - bounds.min.z) < 1.0
        )
    except Exception:
        tiny = False
    if tiny and abs(center.x) < 1.0 and abs(center.y) < 1.0:
        return False
    return abs(center.x) > NEAR_CM or abs(center.y) > NEAR_CM or abs(center.z) > NEAR_CM


def package_file(package_name):
    if not package_name.startswith("/Game/"):
        return ""
    relative = package_name[len("/Game/"):]
    return os.path.join(CONTENT, relative.replace("/", os.sep) + ".uasset")


def actor_package_name(actor):
    try:
        return norm_pkg(actor.get_package().get_name())
    except Exception:
        return ""


result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = result[-1] if isinstance(result, tuple) else result
log("descs %s" % (len(descs) if descs is not None else "none"))

subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
actors = subsystem.get_all_level_actors()
loaded_packages = set()
loaded_static = 0
for actor in actors:
    package_name = actor_package_name(actor)
    if package_name:
        loaded_packages.add(package_name)
    try:
        if actor.get_class().get_name() == "StaticMeshActor":
            loaded_static += 1
    except Exception:
        pass
log("loaded_actors %d loaded_static %d loaded_packages %d" % (len(actors), loaded_static, len(loaded_packages)))

desc_packages = set()
static_near = 0
static_far = 0
static_far_loaded = 0
other_far = 0
targets = []
for desc in descs or []:
    package_name = norm_pkg(getattr(desc, "actor_package", ""))
    if package_name:
        desc_packages.add(package_name)
    if class_name(desc) != "StaticMeshActor":
        if is_far(desc):
            other_far += 1
        continue
    if is_far(desc):
        static_far += 1
        if package_name in loaded_packages:
            static_far_loaded += 1
        else:
            targets.append((desc.guid, package_name))
    else:
        static_near += 1

overlap = len(loaded_packages & desc_packages)
log(
    "static_near %d static_far %d static_far_loaded %d other_far %d targets %d package_overlap %d"
    % (static_near, static_far, static_far_loaded, other_far, len(targets), overlap)
)
sample_loaded = list(loaded_packages)[:3]
sample_desc = list(desc_packages)[:3]
log("sample_loaded %s" % sample_loaded)
log("sample_desc %s" % sample_desc)
flush()

if overlap == 0:
    log("ABORT package names of loaded actors do not match descriptors")
    flush()
    raise SystemExit(0)

if not targets:
    log("READY deleted 0 nothing to delete")
    flush()
    raise SystemExit(0)

library = unreal.WorldPartitionBlueprintLibrary
deleted = 0
missing = 0
failed = 0
files_left = 0
pending_files = []


def save_pending():
    global files_left
    saved = unreal.EditorLoadingAndSavingUtils.save_current_level()
    log("saved %s after %d" % (saved, deleted))
    still = []
    for path in pending_files:
        if path and os.path.isfile(path):
            try:
                os.chmod(path, 0o666)
                os.remove(path)
            except Exception as exc:
                still.append("%s (%s)" % (path, exc))
    files_left += len(still)
    if still[:3]:
        log("files_still %s" % still[:3])
    pending_files[:] = []
    flush()
    return saved


for index in range(0, len(targets), LOAD_BATCH):
    batch = targets[index:index + LOAD_BATCH]
    guids = [item[0] for item in batch]
    wanted = {item[1] for item in batch if item[1]}
    library.load_actors(guids)
    found = []
    seen = set()
    for actor in subsystem.get_all_level_actors():
        try:
            if actor.get_class().get_name() != "StaticMeshActor":
                continue
        except Exception:
            continue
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
        ok = subsystem.destroy_actors(found)
        if ok:
            deleted += len(found)
        else:
            failed += len(found)
            log("destroy_failed batch %d count %d" % (index, len(found)))
    try:
        library.unload_actors(guids)
    except Exception as exc:
        log("unload %s" % exc)
    done = index + len(batch)
    if done % SAVE_EVERY < LOAD_BATCH or done == len(targets):
        log("progress %d/%d deleted %d missing %d failed %d" % (done, len(targets), deleted, missing, failed))
        save_pending()

remaining = 0
result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = result[-1] if isinstance(result, tuple) else result
for desc in descs or []:
    if class_name(desc) == "StaticMeshActor" and is_far(desc):
        remaining += 1
log("READY deleted %d missing %d failed %d files_left %d far_static_remaining %d" % (deleted, missing, failed, files_left, remaining))
flush()
