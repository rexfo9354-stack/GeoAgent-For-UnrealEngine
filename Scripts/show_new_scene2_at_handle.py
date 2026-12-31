# -*- coding: utf-8 -*-
"""Bring new_scene2 related buildings to the current handle and frame them.

The Datasmith handle stays where it is. Only related actors move.
"""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\show_new_scene2_at_handle_status.txt"
LABEL = "new_scene2"


def log(msg):
    unreal.log("SHOW_HANDLE " + str(msg))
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
        out = []
        seen = set()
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


def roots_only(actors):
    ids = set(id(a) for a in actors)
    roots = []
    children = 0
    for actor in actors:
        try:
            parent = actor.get_attach_parent_actor()
        except Exception:
            parent = None
        if parent is not None and id(parent) in ids:
            children += 1
            continue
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


def unhide(actor):
    try:
        actor.set_is_temporarily_hidden_in_editor(False)
    except Exception:
        pass
    try:
        actor.set_actor_hidden_in_game(False)
    except Exception:
        pass


open(STATUS, "w", encoding="utf-8").write("")
log("begin")
scene = find_scene()
if scene is None:
    log("FAIL no new_scene2")
    raise RuntimeError("missing new_scene2")

unhide(scene)
handle = scene.get_actor_location()
rel = related(scene)
roots, children = roots_only(rel)
center, n = cluster_center(roots)
log(
    "handle=%.1f,%.1f,%.1f related=%d roots=%d children=%d"
    % (handle.x, handle.y, handle.z, len(rel), len(roots), children)
)
if center is None:
    log("FAIL no related roots")
    raise RuntimeError("no roots")
log("center_before=%.1f,%.1f,%.1f n=%d" % (center.x, center.y, center.z, n))

delta = unreal.Vector(handle.x - center.x, handle.y - center.y, handle.z - center.z)
dist = (delta.x ** 2 + delta.y ** 2 + delta.z ** 2) ** 0.5
log("delta=%.1f,%.1f,%.1f dist=%.1f" % (delta.x, delta.y, delta.z, dist))

moved = 0
failed = 0
if dist > 100.0:
    for actor in roots:
        unhide(actor)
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
    for actor in rel:
        unhide(actor)
    log("already near handle")

center_after, n_after = cluster_center(roots)
log(
    "moved=%d failed=%d center_after=%.1f,%.1f,%.1f"
    % (moved, failed, center_after.x, center_after.y, center_after.z)
)
sample = roots[0].get_actor_location() if roots else None
if sample is not None:
    log("sample %.1f,%.1f,%.1f" % (sample.x, sample.y, sample.z))

look_at = handle
cam = unreal.Vector(look_at.x, look_at.y - 160000.0, look_at.z + 110000.0)
look = unreal.MathLibrary.find_look_at_rotation(cam, look_at)
try:
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, look)
    log("camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))
except Exception as exc:
    log("camera %s" % exc)

try:
    actors_sub().set_selected_level_actors([scene])
except Exception as exc:
    log("select %s" % exc)

saved = False
try:
    saved = bool(unreal.EditorLoadingAndSavingUtils.save_current_level())
except Exception as exc:
    log("save %s" % exc)
log("DONE saved=%s" % saved)
