# -*- coding: utf-8 -*-
"""Restore new_scene2 after accidental move_new_scene_to_llh (fuzzy label match).

Reverses delta from Saved/new_scene_move_llh_status.txt and restores handle.
Does NOT relocate to 117.20/31.85.
"""
import unreal

LABEL = "new_scene2"
# Inverse of previous accidental move
DX = 488532.2
DY = 186304.4
DZ = -26457.0
HANDLE_BEFORE = unreal.Vector(94800.0, -115377.0, -25150.0)
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\restore_new_scene2_status.txt"


def log(msg):
    unreal.log("RESTORE_SCENE2 " + str(msg))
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


open(STATUS, "w", encoding="utf-8").write("")
scene = find_scene()
if scene is None:
    log("FAIL no %s" % LABEL)
    raise RuntimeError("missing scene")

before = scene.get_actor_location()
rel = related(scene)
roots, child_n = roots_only(rel)
log(
    "handle_now=%.1f,%.1f,%.1f related=%d roots=%d children=%d"
    % (before.x, before.y, before.z, len(rel), len(roots), child_n)
)

delta = unreal.Vector(DX, DY, DZ)
moved = 0
failed = 0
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

scene.set_actor_location(HANDLE_BEFORE, False, True)
after = scene.get_actor_location()
sample = roots[0].get_actor_location() if roots else None

# Frame restored cluster
center = after
if roots:
    sx = sy = sz = 0.0
    for actor in roots[:500]:
        loc = actor.get_actor_location()
        sx += loc.x
        sy += loc.y
        sz += loc.z
    n = min(500, len(roots))
    center = unreal.Vector(sx / n, sy / n, sz / n)
cam = unreal.Vector(center.x, center.y - 120000.0, center.z + 90000.0)
look = unreal.MathLibrary.find_look_at_rotation(cam, center)
try:
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, look)
except Exception as exc:
    log("camera %s" % exc)

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    saved = True
except Exception as exc:
    saved = False
    log("save %s" % exc)

log(
    "READY restored moved=%d failed=%d handle=%.1f,%.1f,%.1f sample=%s saved=%s"
    % (
        moved,
        failed,
        after.x,
        after.y,
        after.z,
        ("%.1f,%.1f,%.1f" % (sample.x, sample.y, sample.z)) if sample else "none",
        saved,
    )
)
