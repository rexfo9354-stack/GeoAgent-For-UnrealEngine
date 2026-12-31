# -*- coding: utf-8 -*-
"""Translate every new_scene2 model so the cluster sits on the drag handle.

The handle is the new_scene2 DatasmithSceneActor. Related actors and
new_scene2 meshes are shifted by the same delta: handle - current cluster
center. Attached children follow their parent. The handle itself stays put.
"""
import unreal

LABEL = "new_scene2"
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\offset_new_scene2_to_handle_status.txt"


def log(msg):
    unreal.log("OFFSET_SCENE2 " + str(msg))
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


def roots_only(actors):
    ids = set(id(a) for a in actors)
    roots, children = [], 0
    for actor in actors:
        try:
            parent = actor.get_attach_parent_actor()
        except Exception:
            parent = None
        if parent is not None and id(parent) in ids:
            children += 1
        else:
            roots.append(actor)
    return roots, children


def cluster_center(actors):
    sx = sy = sz = 0.0
    n = 0
    for actor in actors:
        try:
            loc = actor.get_actor_location()
        except Exception:
            continue
        sx += loc.x
        sy += loc.y
        sz += loc.z
        n += 1
    if n <= 0:
        return None, 0
    return unreal.Vector(sx / n, sy / n, sz / n), n


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

scene = find_scene()
if scene is None:
    log("FAIL no new_scene2")
    raise RuntimeError("missing new_scene2")

handle = scene.get_actor_location()
models, rel_n = collect_models(scene)
roots, children = roots_only(models)
center, n = cluster_center(roots)
log(
    "handle=%.1f,%.1f,%.1f related=%d models=%d roots=%d children=%d"
    % (handle.x, handle.y, handle.z, rel_n, len(models), len(roots), children)
)
if center is None:
    log("FAIL no models")
    raise RuntimeError("no models")

log("center_before=%.1f,%.1f,%.1f n=%d" % (center.x, center.y, center.z, n))
delta = unreal.Vector(handle.x - center.x, handle.y - center.y, handle.z - center.z)
dist = delta.length()
log("delta=%.1f,%.1f,%.1f dist=%.1f" % (delta.x, delta.y, delta.z, dist))

moved = failed = 0
if dist > 1.0:
    for actor in roots:
        try:
            loc = actor.get_actor_location()
            actor.set_actor_location(
                unreal.Vector(loc.x + delta.x, loc.y + delta.y, loc.z + delta.z),
                False,
                True,
            )
            moved += 1
        except Exception:
            failed += 1
else:
    log("already on handle")

center_after, n_after = cluster_center(roots)
handle_after = scene.get_actor_location()
sample = roots[0].get_actor_location() if roots else None
log(
    "READY moved=%d failed=%d handle=%.1f,%.1f,%.1f center_after=%s sample=%s"
    % (
        moved,
        failed,
        handle_after.x,
        handle_after.y,
        handle_after.z,
        ("%.1f,%.1f,%.1f" % (center_after.x, center_after.y, center_after.z))
        if center_after
        else "none",
        ("%.1f,%.1f,%.1f" % (sample.x, sample.y, sample.z)) if sample else "none",
    )
)

look_at = handle_after
cam = unreal.Vector(look_at.x, look_at.y - 120000.0, look_at.z + 90000.0)
look = unreal.MathLibrary.find_look_at_rotation(cam, look_at)
try:
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(
        cam, look
    )
except Exception as exc:
    log("camera %s" % exc)

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    saved = True
except Exception as exc:
    saved = False
    log("save %s" % exc)
log("DONE saved=%s" % saved)
