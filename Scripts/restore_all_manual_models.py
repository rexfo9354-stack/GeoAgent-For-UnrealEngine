# -*- coding: utf-8 -*-
"""Restore all artificial Datasmith building models to Dashu baseline."""
import os
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\restore_all_manual_status.txt"
ASSET = "/Game/CesiumData/hefei_building/new_scene2/new_scene2"
LABEL = "new_scene2"
DASHU_LON, DASHU_LAT, DASHU_H = 117.17079, 31.84059, 284.0
DASHU_HANDLE = unreal.Vector(94800.0, -115377.0, -25150.0)
FAR_CM = 500000.0


def log(msg):
    unreal.log("RESTORE_ALL " + str(msg))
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


def collect_orphans():
    out = []
    for actor in actors_sub().get_all_level_actors():
        path = mesh_path(actor)
        label = ""
        try:
            label = actor.get_actor_label() or ""
        except Exception:
            pass
        if "/hefei_building/new_scene2/" in path or "/new_scene2/" in path:
            out.append(actor)
        elif label.startswith("Shape") or "new_scene2" in label.lower():
            out.append(actor)
    return out


def move_all(actors, dx, dy, dz):
    moved = failed = 0
    for actor in actors:
        try:
            loc = actor.get_actor_location()
            actor.set_actor_location(unreal.Vector(loc.x + dx, loc.y + dy, loc.z + dz), False, True)
            moved += 1
        except Exception:
            failed += 1
    return moved, failed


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


def spawn_scene():
    asset = unreal.EditorAssetLibrary.load_asset(ASSET)
    if asset is None:
        raise RuntimeError("missing asset " + ASSET)
    log("loaded asset %s type=%s" % (ASSET, asset.get_class().get_name()))
    actor = None
    try:
        actor = actors_sub().spawn_actor_from_object(asset, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    except Exception as exc:
        log("spawn_from_object %s" % exc)
    if actor is None:
        cls = getattr(unreal, "DatasmithSceneActor", None)
        actor = actors_sub().spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
        for prop in ("scene", "Scene"):
            try:
                actor.set_editor_property(prop, asset)
                break
            except Exception:
                pass
    if actor is None:
        raise RuntimeError("spawn failed")
    actor.set_actor_label(LABEL)
    try:
        actor.set_folder_path("HefeiCity")
    except Exception:
        pass
    return actor


def restore_georef():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    georef = unreal.CesiumGeoreference.get_default_georeference(world)
    georef.set_editor_property("origin_placement", unreal.OriginPlacement.CARTOGRAPHIC_ORIGIN)
    georef.set_origin_longitude_latitude_height(unreal.Vector(DASHU_LON, DASHU_LAT, DASHU_H))
    try:
        georef.set_actor_label("DashuMountain")
    except Exception:
        pass
    georef.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
    o = georef.get_origin_longitude_latitude_height()
    log("georef lon=%.5f lat=%.5f h=%.1f" % (o.x, o.y, o.z))


def run_restore():
    open(STATUS, "w", encoding="utf-8").write("")
    log("begin")
    restore_georef()

    removed = 0
    for actor in list(actors_sub().get_all_level_actors()):
        try:
            label = actor.get_actor_label() or ""
        except Exception:
            continue
        if label.startswith("GisTask") or label.startswith("GisLightWall") or label == "PS_EditorStreamerHost":
            actors_sub().destroy_actor(actor)
            removed += 1
    log("removed_temp %d" % removed)

    orphans = collect_orphans()
    log("orphan_meshes %d" % len(orphans))

    scene = find_scene()
    if scene is None:
        log("scene missing -> spawn")
        scene = spawn_scene()
        log("spawned %s" % scene.get_actor_label())
    else:
        loc = scene.get_actor_location()
        log("scene present handle=%.1f,%.1f,%.1f" % (loc.x, loc.y, loc.z))

    rel = related(scene)
    log("related %d" % len(rel))
    models = list(rel)
    seen = set(id(a) for a in models)
    for actor in orphans:
        if id(actor) in seen or actor == scene:
            continue
        models.append(actor)
        seen.add(id(actor))
    log("models %d" % len(models))

    handle = scene.get_actor_location()
    roots, child_n = roots_only(models)
    far = [a for a in roots if (a.get_actor_location() - handle).length() > FAR_CM]
    if far:
        center, n = cluster_center(far)
        if center is not None:
            moved, failed = move_all(far, handle.x - center.x, handle.y - center.y, handle.z - center.z)
            log("pull_to_handle n=%d moved=%d failed=%d children=%d" % (n, moved, failed, child_n))

    handle = scene.get_actor_location()
    moved, failed = move_all(models, DASHU_HANDLE.x - handle.x, DASHU_HANDLE.y - handle.y, DASHU_HANDLE.z - handle.z)
    scene.set_actor_location(DASHU_HANDLE, False, True)
    scene.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
    log("park_dashu moved=%d failed=%d" % (moved, failed))

    rel = related(scene) or models
    roots, child_n = roots_only(rel)
    handle = scene.get_actor_location()
    far = [a for a in roots if (a.get_actor_location() - handle).length() > FAR_CM]
    if far:
        center, n = cluster_center(far)
        if center is not None:
            moved, failed = move_all(far, handle.x - center.x, handle.y - center.y, handle.z - center.z)
            log("final_pull n=%d moved=%d failed=%d" % (n, moved, failed))

    center, n = cluster_center(rel)
    handle = scene.get_actor_location()
    log(
        "READY handle=%.1f,%.1f,%.1f center=%s related=%d"
        % (
            handle.x,
            handle.y,
            handle.z,
            ("%.1f,%.1f,%.1f" % (center.x, center.y, center.z)) if center else "none",
            len(rel),
        )
    )

    cam = unreal.Vector(0.0, 80000.0, 55000.0)
    rot = unreal.Rotator()
    rot.pitch = -36.87
    rot.yaw = 90.0
    rot.roll = 0.0
    try:
        unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, rot)
    except Exception as exc:
        log("camera %s" % exc)

    try:
        unreal.EditorLoadingAndSavingUtils.save_current_level()
        saved = True
    except Exception as exc:
        saved = False
        log("save %s" % exc)
    log("DONE saved=%s" % saved)


# Called from init_unreal after map load: run immediately.
run_restore()
