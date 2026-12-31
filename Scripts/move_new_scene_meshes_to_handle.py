# -*- coding: utf-8 -*-
"""Move new_scene static meshes onto the Datasmith drag handle.

The handle is the new_scene actor location. Meshes far from that handle are
translated together so their center lands on the handle. Meshes already near
the handle stay put. The handle itself is not moved.
"""
import unreal

LABEL = "new_scene"
FAR_CM = 500000.0  # 5 km; imported coordinates are thousands of km away
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\new_scene_move_status.txt"


def _log(msg):
    unreal.log("NEW_SCENE_MOVE " + msg)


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
    exact = []
    fuzzy = []
    for actor in _actors():
        try:
            label = actor.get_actor_label()
        except Exception:
            continue
        if actor.get_class().get_name() != "DatasmithSceneActor":
            continue
        if label == LABEL:
            exact.append(actor)
        elif LABEL.lower() in (label or "").lower():
            fuzzy.append(actor)
    if exact:
        return exact[0]
    return fuzzy[0] if fuzzy else None


def _related(scene):
    out = []
    for prop in ("related_actors", "RelatedActors"):
        try:
            value = scene.get_editor_property(prop)
        except Exception:
            continue
        if not value:
            continue
        try:
            items = value.values()
        except Exception:
            items = []
        for actor in items:
            if actor:
                out.append(actor)
        if out:
            break
    return out


def _mesh_path(actor):
    try:
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
    except Exception:
        return ""
    if comp is None:
        return ""
    mesh = comp.static_mesh
    if mesh is None:
        return ""
    try:
        return mesh.get_path_name()
    except Exception:
        return ""


def _is_scene_mesh(actor, scene):
    if actor == scene:
        return False
    cls = actor.get_class().get_name()
    if cls == "DatasmithSceneActor":
        return False
    path = _mesh_path(actor)
    if "/new_scene/" in path.replace("\\", "/"):
        return True
    if cls == "StaticMeshActor":
        try:
            label = actor.get_actor_label() or ""
        except Exception:
            label = ""
        if label.startswith("Shape_") or "new_scene" in label.lower():
            return True
    return False


def _collect(scene):
    seen = set()
    meshes = []

    def add(actor):
        if actor is None or actor == scene:
            return
        key = id(actor)
        if key in seen:
            return
        if not _is_scene_mesh(actor, scene) and actor.get_class().get_name() != "StaticMeshActor":
            # Related actors can be static mesh actors whose path check already passed,
            # or other datasmith nodes. Only move static meshes.
            try:
                if actor.get_component_by_class(unreal.StaticMeshComponent) is None:
                    return
            except Exception:
                return
        seen.add(key)
        meshes.append(actor)

    for actor in _related(scene):
        add(actor)
    if meshes:
        return meshes
    for actor in _actors():
        if _is_scene_mesh(actor, scene):
            add(actor)
    return meshes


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
        _write("FAIL no new_scene DatasmithSceneActor")
        return

    handle = _loc(scene)
    meshes = _collect(scene)
    _log("handle=%.1f,%.1f,%.1f candidates=%d" % (handle.x, handle.y, handle.z, len(meshes)))
    if not meshes:
        _write("FAIL no static meshes label=%s" % scene.get_actor_label())
        return

    far = []
    for actor in meshes:
        try:
            loc = _loc(actor)
        except Exception:
            continue
        if (loc - handle).length() > FAR_CM:
            far.append((actor, loc))
    if not far:
        _write(
            "ALREADY n=%d handle=%.1f,%.1f,%.1f"
            % (len(meshes), handle.x, handle.y, handle.z)
        )
        return

    sx = sy = sz = 0.0
    radius = 0.0
    for _actor, loc in far:
        sx += loc.x
        sy += loc.y
        sz += loc.z
    n = float(len(far))
    center = unreal.Vector(sx / n, sy / n, sz / n)
    for _actor, loc in far:
        radius = max(radius, (loc - center).length())
    delta = handle - center
    _log(
        "far=%d center=%.1f,%.1f,%.1f radius_cm=%.1f delta=%.1f,%.1f,%.1f"
        % (len(far), center.x, center.y, center.z, radius, delta.x, delta.y, delta.z)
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
        with unreal.ScopedEditorTransaction("Move new_scene meshes to handle"):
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
        "READY moved=%d failed=%d near=%d handle=%.1f,%.1f,%.1f sample=%.1f,%.1f,%.1f saved=%s"
        % (
            moved,
            failed,
            len(meshes) - len(far),
            handle.x,
            handle.y,
            handle.z,
            sample.x,
            sample.y,
            sample.z,
            saved,
        )
    )


if __name__ == "__main__":
    setup()
