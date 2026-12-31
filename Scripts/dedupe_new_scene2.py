# -*- coding: utf-8 -*-
"""Probe and remove duplicate new_scene2 models; keep the last in each group."""
import unreal

LABEL = "new_scene2"
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\dedupe_new_scene2_status.txt"


def log(msg):
    unreal.log("DEDUPE_SCENE2 " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def find_scenes():
    out = []
    for actor in actors_sub().get_all_level_actors():
        try:
            if actor.get_class().get_name() != "DatasmithSceneActor":
                continue
            if (actor.get_actor_label() or "") == LABEL:
                out.append(actor)
        except Exception:
            continue
    return out


def related(scene):
    for prop in ("related_actors", "RelatedActors"):
        try:
            value = scene.get_editor_property(prop)
        except Exception:
            continue
        if not value:
            continue
        try:
            items = list(value.values())
        except Exception:
            items = []
        out, seen = [], set()
        for actor in items:
            if not actor or actor == scene:
                continue
            key = id(actor)
            if key in seen:
                continue
            seen.add(key)
            out.append(actor)
        if out:
            return out
    return []


def mesh_path(actor):
    try:
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
        if comp and comp.static_mesh:
            return comp.static_mesh.get_path_name().replace("\\", "/")
    except Exception:
        pass
    return ""


def collect_models(scene):
    rel = related(scene)
    models = list(rel)
    seen = set(id(a) for a in models)
    for actor in actors_sub().get_all_level_actors():
        if id(actor) in seen or actor == scene:
            continue
        path = mesh_path(actor)
        label = ""
        try:
            label = actor.get_actor_label() or ""
        except Exception:
            pass
        if "/hefei_building/new_scene2/" in path or "/new_scene2/" in path:
            models.append(actor)
            seen.add(id(actor))
        elif label.startswith("Shape") or "new_scene2" in label.lower():
            models.append(actor)
            seen.add(id(actor))
    return models


def destroy_list(actors):
    sub = actors_sub()
    deleted = failed = 0
    for actor in actors:
        try:
            sub.destroy_actor(actor)
            deleted += 1
        except Exception:
            failed += 1
    return deleted, failed


def keep_last(groups):
    to_delete = []
    dup_groups = 0
    for group in groups:
        if len(group) < 2:
            continue
        dup_groups += 1
        to_delete.extend(group[:-1])
    return to_delete, dup_groups


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

scenes = find_scenes()
log("scene_count=%d" % len(scenes))
if not scenes:
    log("FAIL no new_scene2")
    raise RuntimeError("missing scene")

# Extra scene actors: keep last
if len(scenes) > 1:
    extra_scenes = scenes[:-1]
    # Delete extra scenes AND their related actors (keep last scene's set)
    extra_models = []
    for sc in extra_scenes:
        extra_models.extend(related(sc))
    extra_models.extend(extra_scenes)
    d0, f0 = destroy_list(extra_models)
    log("extra_scenes_deleted=%d failed=%d" % (d0, f0))
    scenes = find_scenes()

scene = scenes[-1]
models = collect_models(scene)
log("models=%d" % len(models))

statics = []
roots = []
meshloc_groups = {}
label_groups = {}
loc_groups = {}

for actor in models:
    try:
        label = actor.get_actor_label() or ""
        loc = actor.get_actor_location()
    except Exception:
        continue
    path = mesh_path(actor)
    label_groups.setdefault(label, []).append(actor)
    if path:
        statics.append(actor)
        meshloc_groups.setdefault(
            "%s|%.0f,%.0f,%.0f" % (path, loc.x, loc.y, loc.z), []
        ).append(actor)
        loc_groups.setdefault("%.0f,%.0f,%.0f" % (loc.x, loc.y, loc.z), []).append(actor)
    else:
        roots.append(actor)

log(
    "statics=%d roots=%d unique_labels=%d unique_meshloc=%d unique_loc=%d"
    % (
        len(statics),
        len(roots),
        len(label_groups),
        len(meshloc_groups),
        len(loc_groups),
    )
)

# Probe samples
dup_label_n = sum(1 for g in label_groups.values() if len(g) > 1)
dup_meshloc_n = sum(1 for g in meshloc_groups.values() if len(g) > 1)
dup_loc_n = sum(1 for g in loc_groups.values() if len(g) > 1)
log(
    "probe dup_label_groups=%d dup_meshloc_groups=%d dup_loc_groups=%d"
    % (dup_label_n, dup_meshloc_n, dup_loc_n)
)
shown = 0
for label, group in sorted(label_groups.items(), key=lambda kv: -len(kv[1])):
    if len(group) < 2:
        break
    log("label_dup %d %s" % (len(group), label))
    shown += 1
    if shown >= 12:
        break
shown = 0
for key, group in sorted(meshloc_groups.items(), key=lambda kv: -len(kv[1])):
    if len(group) < 2:
        break
    short = key if len(key) < 120 else key[:60] + "..."
    log("meshloc_dup %d %s" % (len(group), short))
    shown += 1
    if shown >= 12:
        break

# Delete strategy:
# 1) Same label -> keep last
# 2) Same mesh+location remaining -> keep last
# 3) After deletes, orphan _Root whose mesh is gone -> delete
to_delete = []

# Label dups: keep last (covers Shape / Shape_Root copied twice)
lab_del, _ = keep_last(label_groups.values())
to_delete.extend(lab_del)

del_ids = set(id(a) for a in to_delete)
# Mesh+loc dups among actors not already scheduled
remain_meshloc = {}
for key, group in meshloc_groups.items():
    left = [a for a in group if id(a) not in del_ids]
    if len(left) > 1:
        remain_meshloc[key] = left
ml_del, _ = keep_last(remain_meshloc.values())
to_delete.extend(ml_del)

seen = set()
uniq = []
for actor in to_delete:
    if id(actor) in seen:
        continue
    seen.add(id(actor))
    uniq.append(actor)

log("to_delete=%d" % len(uniq))
deleted, failed = destroy_list(uniq)
log("deleted=%d failed=%d" % (deleted, failed))

# Orphan roots: label Shape_N_Root without surviving Shape_N mesh, keep last if any mesh
remaining = collect_models(scene)
mesh_labels = set()
root_groups = {}
for actor in remaining:
    path = mesh_path(actor)
    try:
        label = actor.get_actor_label() or ""
    except Exception:
        label = ""
    if path:
        mesh_labels.add(label)
    else:
        root_groups.setdefault(label, []).append(actor)

orphan = []
for label, group in root_groups.items():
    mesh_label = label[:-5] if label.endswith("_Root") else label
    if mesh_label not in mesh_labels and label not in mesh_labels:
        orphan.extend(group)
        continue
    if len(group) > 1:
        orphan.extend(group[:-1])

d2, f2 = destroy_list(orphan)
log("orphan_or_dup_roots_deleted=%d failed=%d" % (d2, f2))

final = collect_models(scene)
final_labels = {}
final_meshloc = 0
for actor in final:
    try:
        lab = actor.get_actor_label() or ""
        loc = actor.get_actor_location()
    except Exception:
        continue
    final_labels.setdefault(lab, 0)
    final_labels[lab] += 1
    path = mesh_path(actor)
    if path:
        final_meshloc += 1
still_label_dups = sum(1 for n in final_labels.values() if n > 1)
log(
    "READY remaining=%d deleted_total=%d still_label_dups=%d"
    % (len(final), deleted + d2, still_label_dups)
)

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    saved = True
except Exception as exc:
    saved = False
    log("save %s" % exc)
log("DONE saved=%s" % saved)
