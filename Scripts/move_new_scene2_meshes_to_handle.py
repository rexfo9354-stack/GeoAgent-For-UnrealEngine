# -*- coding: utf-8 -*-
"""Move new_scene2 buildings onto the Datasmith drag handle.

The handle is the new_scene2 actor location. Related actors far from that
handle are translated together so their center lands on the handle. Actors
attached to another related actor are left to follow their parent. Actors
already near the handle stay put. The handle itself is not moved.
"""
import unreal

LABEL = "new_scene2"
FAR_CM = 500000.0
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\new_scene2_move_status.txt"


def _log(msg):
    unreal.log("NEW_SCENE2_MOVE " + msg)


def _write(msg):
    try:
        with open(STATUS, "w", encoding="utf-8") as handle:
            handle.write(msg + "\n")
    except Exception:
        pass
    _log(msg)


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()


def _find_scene():
    for actor in _actors():
        try:
            if actor.get_class().get_name() != "DatasmithSceneActor":
                continue
            if actor.get_actor_label() == LABEL:
                return actor
        except Exception:
            continue
    return None


def _related(scene):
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


def _loc(actor):
    return actor.get_actor_location()


def _frame(center, radius):
    back = max(80000.0, min(radius * 1.8, 400000.0))
    cam = unreal.Vector(center.x, center.y - back, center.z + back * 0.55)
    look = unreal.MathLibrary.find_look_at_rotation(cam, center)
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, look)


def setup():
    scene = _find_scene()
    if scene is None:
        _write("FAIL no new_scene2 DatasmithSceneActor")
        return

    handle = _loc(scene)
    related = _related(scene)
    _log("handle=%.1f,%.1f,%.1f related=%d" % (handle.x, handle.y, handle.z, len(related)))
    if not related:
        _write("FAIL no related actors")
        return

    related_ids = set(id(actor) for actor in related)
    far = []
    children = 0
    near = 0
    for actor in related:
        try:
            parent = actor.get_attach_parent_actor()
        except Exception:
            parent = None
        if parent is not None and id(parent) in related_ids:
            children += 1
            continue
        try:
            loc = _loc(actor)
        except Exception:
            continue
        if (loc - handle).length() > FAR_CM:
            far.append((actor, loc))
        else:
            near += 1

    if not far:
        _write(
            "ALREADY related=%d near=%d children=%d handle=%.1f,%.1f,%.1f"
            % (len(related), near, children, handle.x, handle.y, handle.z)
        )
        return

    sx = sy = sz = 0.0
    radius = 0.0
    for _actor, loc in far:
        sx += loc.x
        sy += loc.y
        sz += loc.z
    count = float(len(far))
    center = unreal.Vector(sx / count, sy / count, sz / count)
    for _actor, loc in far:
        radius = max(radius, (loc - center).length())
    delta = handle - center
    _log(
        "far=%d children=%d near=%d center=%.1f,%.1f,%.1f radius_cm=%.1f delta=%.1f,%.1f,%.1f"
        % (len(far), children, near, center.x, center.y, center.z, radius, delta.x, delta.y, delta.z)
    )

    moved = 0
    failed = 0

    def _apply():
        nonlocal moved, failed
        for actor, loc in far:
            try:
                actor.set_actor_location(loc + delta, False, True)
                moved += 1
            except Exception:
                failed += 1

    try:
        with unreal.ScopedEditorTransaction("Move new_scene2 actors to handle"):
            _apply()
    except Exception as exc:
        _log("transaction %s" % exc)
        if moved == 0:
            _apply()

    sample = _loc(far[0][0])
    try:
        cam, _rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
        if (cam - center).length() + 1000.0 < (cam - handle).length():
            _frame(handle, radius)
    except Exception as exc:
        _log("camera %s" % exc)

    try:
        unreal.EditorLoadingAndSavingUtils.save_current_level()
        saved = True
    except Exception as exc:
        saved = False
        _log("save %s" % exc)

    _write(
        "READY moved=%d failed=%d near=%d children=%d handle=%.1f,%.1f,%.1f sample=%.1f,%.1f,%.1f radius_cm=%.1f saved=%s"
        % (
            moved,
            failed,
            near,
            children,
            handle.x,
            handle.y,
            handle.z,
            sample.x,
            sample.y,
            sample.z,
            radius,
            saved,
        )
    )


if __name__ == "__main__":
    setup()
