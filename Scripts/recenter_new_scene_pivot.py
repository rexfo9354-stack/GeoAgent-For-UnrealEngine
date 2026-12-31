# -*- coding: utf-8 -*-
"""Move new_scene gizmo/pivot to RelatedActors cluster center; keep buildings fixed."""
import unreal

LABEL = "new_scene"
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\new_scene_pivot_status.txt"


def _log(msg):
    unreal.log("NEW_SCENE_PIVOT " + msg)


def _write(msg):
    try:
        with open(STATUS, "w", encoding="utf-8") as f:
            f.write(msg + "\n")
    except Exception:
        pass
    _log(msg)


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _find_scene():
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label() == LABEL and actor.get_class().get_name() == "DatasmithSceneActor":
            return actor
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label() == LABEL:
            return actor
    return None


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
            for _k, actor in value.items():
                if actor:
                    out.append(actor)
        except Exception:
            try:
                for actor in value.values():
                    if actor:
                        out.append(actor)
            except Exception:
                pass
        if out:
            break
    seen = set()
    uniq = []
    for actor in out:
        i = id(actor)
        if i in seen:
            continue
        seen.add(i)
        uniq.append(actor)
    return uniq


def setup():
    _write("START_GIZMO_ONLY")
    scene = _find_scene()
    if not scene:
        _write("FAIL no new_scene")
        return

    before = scene.get_actor_location()
    related = _related(scene)
    _log("related=%d gizmo=%.1f,%.1f,%.1f" % (len(related), before.x, before.y, before.z))
    if not related:
        _write("FAIL no RelatedActors")
        return

    sx = sy = sz = 0.0
    n = 0
    snaps = []
    for actor in related:
        try:
            loc = actor.get_actor_location()
            rot = actor.get_actor_rotation()
            scale = actor.get_actor_scale3d()
        except Exception:
            continue
        snaps.append((actor, loc, rot, scale))
        sx += loc.x
        sy += loc.y
        sz += loc.z
        n += 1
    if n <= 0:
        _write("FAIL empty locations")
        return

    center = unreal.Vector(sx / n, sy / n, sz / n)
    gap = (center - before).length()
    _log("center=%.1f,%.1f,%.1f gap_cm=%.1f n=%d" % (center.x, center.y, center.z, gap, n))

    # Detach children keep world so moving scene root does not drag them
    attached = []
    try:
        tmp = []
        scene.get_attached_actors(tmp, False, True)
        attached = list(tmp)
    except Exception:
        attached = []
    for child in attached:
        try:
            child.detach_from_actor(
                unreal.DetachmentRule.KEEP_WORLD,
                unreal.DetachmentRule.KEEP_WORLD,
                unreal.DetachmentRule.KEEP_WORLD,
            )
        except Exception:
            pass

    scene.set_actor_location(center, False, True)

    # Restore related world transforms
    for actor, loc, rot, scale in snaps:
        try:
            actor.set_actor_location(loc, False, True)
            actor.set_actor_rotation(rot, False)
            actor.set_actor_scale3d(scale)
        except Exception:
            pass

    for child in attached:
        try:
            child.attach_to_actor(
                scene,
                unreal.Name(),
                unreal.AttachmentRule.KEEP_WORLD,
                unreal.AttachmentRule.KEEP_WORLD,
                unreal.AttachmentRule.KEEP_WORLD,
                False,
            )
        except Exception:
            pass

    after = scene.get_actor_location()
    cam = unreal.Vector(center.x, center.y - 200000.0, center.z + 120000.0)
    look = unreal.MathLibrary.find_look_at_rotation(cam, center)
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, look)

    _write(
        "READY n=%d gap_cm=%.1f gizmo_before=%.1f,%.1f,%.1f gizmo_after=%.1f,%.1f,%.1f"
        % (n, gap, before.x, before.y, before.z, after.x, after.y, after.z)
    )


setup()
