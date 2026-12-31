# -*- coding: utf-8 -*-
"""Probe duplicate patterns inside new_scene2 related/orphan models."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_new_scene2_dupes.txt"
LABEL = "new_scene2"


def log(msg):
    unreal.log("PROBE_DUPES " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def find_scene():
    for actor in actors_sub().get_all_level_actors():
        try:
            if actor.get_class().get_name() != "DatasmithSceneActor":
                continue
            if (actor.get_actor_label() or "") == LABEL:
                return actor
        except Exception:
            continue
    return None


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
    return models, len(rel)


open(STATUS, "w", encoding="utf-8").write("")
scene = find_scene()
if scene is None:
    log("FAIL no scene")
    raise RuntimeError("no scene")

models, rel_n = collect_models(scene)
log("related=%d models=%d" % (rel_n, len(models)))

by_label = {}
by_mesh = {}
by_mesh_loc = {}
statics = 0
roots = 0
for actor in models:
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
        loc = actor.get_actor_location()
    except Exception:
        continue
    by_label.setdefault(label, []).append(actor)
    path = mesh_path(actor)
    if path:
        statics += 1
        by_mesh.setdefault(path, []).append(actor)
        key = "%s@%.0f,%.0f,%.0f" % (path, loc.x, loc.y, loc.z)
        by_mesh_loc.setdefault(key, []).append(actor)
    elif label.endswith("_Root") or cls == "Actor":
        roots += 1

dup_labels = [(k, len(v)) for k, v in by_label.items() if len(v) > 1]
dup_labels.sort(key=lambda x: -x[1])
dup_mesh = [(k, len(v)) for k, v in by_mesh.items() if len(v) > 1]
dup_mesh.sort(key=lambda x: -x[1])
dup_ml = [(k, len(v)) for k, v in by_mesh_loc.items() if len(v) > 1]
dup_ml.sort(key=lambda x: -x[1])

log("statics=%d roots_like=%d unique_labels=%d unique_meshes=%d" % (statics, roots, len(by_label), len(by_mesh)))
log("dup_label_groups=%d actors_in_dup_labels=%d" % (len(dup_labels), sum(n for _, n in dup_labels)))
log("dup_mesh_groups=%d (same mesh reused is normal)" % len(dup_mesh))
log("dup_mesh_same_loc_groups=%d actors=%d" % (len(dup_ml), sum(n for _, n in dup_ml)))

for label, n in dup_labels[:15]:
    log("label_dup %d %s" % (n, label))
for key, n in dup_ml[:15]:
    short = key
    if len(short) > 140:
        short = short[:70] + "..." + short[-50:]
    log("meshloc_dup %d %s" % (n, short))

# location-only clusters rounded to 1cm for static meshes
by_loc = {}
for actor in models:
    if not mesh_path(actor):
        continue
    loc = actor.get_actor_location()
    key = "%.0f,%.0f,%.0f" % (loc.x, loc.y, loc.z)
    by_loc.setdefault(key, []).append(actor)
dup_loc = [(k, len(v)) for k, v in by_loc.items() if len(v) > 1]
dup_loc.sort(key=lambda x: -x[1])
log("dup_loc_groups=%d actors=%d" % (len(dup_loc), sum(n for _, n in dup_loc)))
for key, n in dup_loc[:10]:
    labels = []
    for actor in by_loc[key][:4]:
        labels.append(actor.get_actor_label() or "?")
    log("loc_dup %d @%s labels=%s" % (n, key, ",".join(labels)))

log("DONE")
