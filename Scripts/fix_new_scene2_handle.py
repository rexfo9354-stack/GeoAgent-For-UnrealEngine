# -*- coding: utf-8 -*-
"""Move new_scene2 + related meshes to the original Dashu handle."""
import unreal

LABEL = "new_scene2"
ASSET = "/Game/CesiumData/hefei_building/new_scene2/new_scene2"
# Original correct handle (pre-accidental move / pre park_dashu)
TARGET = unreal.Vector(94800.0, -115377.0, -25150.0)
FAR_CM = 500000.0
STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\fix_new_scene2_handle_status.txt"


def log(msg):
    unreal.log("FIX_SCENE2_HANDLE " + str(msg))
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


def spawn_scene():
    asset = unreal.EditorAssetLibrary.load_asset(ASSET)
    if asset is None:
        raise RuntimeError("missing asset " + ASSET)
    actor = None
    try:
        actor = actors_sub().spawn_actor_from_object(
            asset, TARGET, unreal.Rotator(0, 0, 0)
        )
    except Exception as exc:
        log("spawn_from_object %s" % exc)
    if actor is None:
        cls = getattr(unreal, "DatasmithSceneActor", None)
        actor = actors_sub().spawn_actor_from_class(cls, TARGET, unreal.Rotator(0, 0, 0))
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
    actor.set_actor_location(TARGET, False, True)
    return actor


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


def move_all(actors, dx, dy, dz):
    moved = failed = 0
    for actor in actors:
        try:
            loc = actor.get_actor_location()
            actor.set_actor_location(
                unreal.Vector(loc.x + dx, loc.y + dy, loc.z + dz), False, True
            )
            moved += 1
        except Exception:
            failed += 1
    return moved, failed


open(STATUS, "w", encoding="utf-8").write("")
log("begin")
log("target=%.1f,%.1f,%.1f" % (TARGET.x, TARGET.y, TARGET.z))

scene = find_scene()
if scene is None:
    log("scene missing -> spawn")
    scene = spawn_scene()
    log("spawned %s" % scene.get_actor_label())
else:
    before = scene.get_actor_location()
    log("handle_now=%.1f,%.1f,%.1f" % (before.x, before.y, before.z))

rel = related(scene) or []
orphans = collect_orphans()
models = list(rel)
seen = set(id(a) for a in models)
for actor in orphans:
    if id(actor) in seen or actor == scene:
        continue
    models.append(actor)
    seen.add(id(actor))
log("related=%d orphans=%d models=%d" % (len(rel), len(orphans), len(models)))

before = scene.get_actor_location()
dx = TARGET.x - before.x
dy = TARGET.y - before.y
dz = TARGET.z - before.z
if abs(dx) + abs(dy) + abs(dz) > 1.0:
    moved, failed = move_all(models, dx, dy, dz)
    scene.set_actor_location(TARGET, False, True)
    log("translate_handle moved=%d failed=%d delta=%.1f,%.1f,%.1f" % (moved, failed, dx, dy, dz))
else:
    log("handle already at target")

scene.set_actor_location(TARGET, False, True)
scene.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)

roots, child_n = roots_only(models)
handle = scene.get_actor_location()
far = [a for a in roots if (a.get_actor_location() - handle).length() > FAR_CM]
if far:
    center, n = cluster_center(far)
    if center is not None:
        m2, f2 = move_all(
            far, handle.x - center.x, handle.y - center.y, handle.z - center.z
        )
        log("pull_far n=%d moved=%d failed=%d children=%d" % (n, m2, f2, child_n))

# Also pull all roots whose cluster center is off handle (covers near-but-wrong groups)
if roots:
    center, n = cluster_center(roots)
    if center is not None:
        dist = (center - handle).length()
        if dist > 5000.0:
            m3, f3 = move_all(
                roots, handle.x - center.x, handle.y - center.y, handle.z - center.z
            )
            log("recenter moved=%d failed=%d dist=%.1f" % (m3, f3, dist))

center, n = cluster_center(models)
handle = scene.get_actor_location()
sample = roots[0].get_actor_location() if roots else None
log(
    "READY handle=%.1f,%.1f,%.1f center=%s sample=%s models=%d"
    % (
        handle.x,
        handle.y,
        handle.z,
        ("%.1f,%.1f,%.1f" % (center.x, center.y, center.z)) if center else "none",
        ("%.1f,%.1f,%.1f" % (sample.x, sample.y, sample.z)) if sample else "none",
        len(models),
    )
)

look_at = center if center is not None else handle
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
