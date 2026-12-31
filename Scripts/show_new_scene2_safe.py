# -*- coding: utf-8 -*-
"""Load only new_scene2 related buildings, place them on the handle, save, and frame."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\show_new_scene2_safe_status.txt"
LABEL = "new_scene2"
BATCH = 300
FAR_HINT = unreal.Vector(51799543.0, -352481669.0, -24700.0)
FAR_RADIUS = 1500000.0


def log(msg):
    unreal.log("SHOW_SAFE " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def get_descs():
    result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
    if isinstance(result, tuple):
        return list(result[-1] or [])
    return list(result or [])


def desc_label(desc):
    try:
        return str(desc.label)
    except Exception:
        try:
            return str(desc.get_editor_property("label"))
        except Exception:
            return ""


def desc_class(desc):
    native = getattr(desc, "native_class", None)
    if native is None:
        return ""
    try:
        return native.get_name()
    except Exception:
        return str(native)


def desc_center(desc):
    try:
        bounds = desc.bounds
        return (bounds.min + bounds.max) * 0.5
    except Exception:
        return None


def dist(a, b):
    dx = a.x - b.x
    dy = a.y - b.y
    dz = a.z - b.z
    return (dx * dx + dy * dy + dz * dz) ** 0.5


def load_pin(guids):
    library = unreal.WorldPartitionBlueprintLibrary
    total = 0
    for index in range(0, len(guids), BATCH):
        batch = guids[index:index + BATCH]
        library.load_actors(batch)
        try:
            library.pin_actors(batch)
        except Exception as exc:
            log("pin %s" % exc)
        total += len(batch)
        if total == len(batch) or total % 3000 < BATCH:
            log("load %d/%d" % (total, len(guids)))
    return total


def find_scene():
    for actor in actors_sub().get_all_level_actors():
        try:
            if actor.get_class().get_name() == "DatasmithSceneActor" and (actor.get_actor_label() or "") == LABEL:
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
        loc = actor.get_actor_location()
        sx += loc.x
        sy += loc.y
        sz += loc.z
        n += 1
    if n <= 0:
        return None
    return unreal.Vector(sx / n, sy / n, sz / n)


def unhide(actor):
    try:
        actor.set_is_temporarily_hidden_in_editor(False)
    except Exception:
        pass
    try:
        actor.set_actor_hidden_in_game(False)
    except Exception:
        pass


def mark_dirty(actor):
    try:
        actor.modify()
    except Exception:
        pass
    try:
        package = actor.get_outermost()
        package.set_dirty_flag(True)
    except Exception:
        try:
            actor.mark_package_dirty()
        except Exception:
            pass


open(STATUS, "w", encoding="utf-8").write("")
log("begin")
log("loaded_before %d" % len(actors_sub().get_all_level_actors()))

descs = get_descs()
log("descs %d" % len(descs))

scene_guids = []
far_guids = []
near_handle_guids = []
handle_guess = unreal.Vector(90020.0, -88790.0, -24700.0)
for desc in descs:
    guid = desc.guid
    label = desc_label(desc)
    cls = desc_class(desc)
    center = desc_center(desc)
    if label == LABEL or cls == "DatasmithSceneActor":
        scene_guids.append(guid)
        if center is not None and label == LABEL:
            handle_guess = center
        continue
    if center is None:
        continue
    if dist(center, FAR_HINT) <= FAR_RADIUS:
        far_guids.append(guid)
    elif dist(center, handle_guess) <= FAR_RADIUS and label.startswith("Shape"):
        near_handle_guids.append(guid)

log("scene_guids %d far_guids %d near_shape %d" % (len(scene_guids), len(far_guids), len(near_handle_guids)))
if scene_guids:
    load_pin(scene_guids)
if far_guids:
    load_pin(far_guids)
elif near_handle_guids:
    load_pin(near_handle_guids)

scene = find_scene()
if scene is None:
    log("FAIL no new_scene2")
    raise RuntimeError("missing new_scene2")

unhide(scene)
handle = scene.get_actor_location()
rel = related(scene)
log("handle %.1f,%.1f,%.1f related=%d loaded_now=%d" % (
    handle.x, handle.y, handle.z, len(rel), len(actors_sub().get_all_level_actors())
))
if not rel:
    log("FAIL no related")
    raise RuntimeError("no related")

for actor in rel:
    unhide(actor)

roots, children = roots_only(rel)
center = cluster_center(roots)
log("roots=%d children=%d center=%.1f,%.1f,%.1f" % (len(roots), children, center.x, center.y, center.z))
delta = unreal.Vector(handle.x - center.x, handle.y - center.y, handle.z - center.z)
move_dist = (delta.x ** 2 + delta.y ** 2 + delta.z ** 2) ** 0.5
log("delta dist %.1f" % move_dist)

moved = 0
if move_dist > 100.0:
    for actor in roots:
        loc = actor.get_actor_location()
        actor.set_actor_location(
            unreal.Vector(loc.x + delta.x, loc.y + delta.y, loc.z + delta.z),
            False,
            True,
        )
        mark_dirty(actor)
        moved += 1
    for actor in rel:
        mark_dirty(actor)
log("moved %d" % moved)

center_after = cluster_center(roots)
log("center_after %.1f,%.1f,%.1f" % (center_after.x, center_after.y, center_after.z))
sample = roots[0].get_actor_location()
log("sample %.1f,%.1f,%.1f" % (sample.x, sample.y, sample.z))

look_at = handle
cam = unreal.Vector(look_at.x, look_at.y - 160000.0, look_at.z + 110000.0)
look = unreal.MathLibrary.find_look_at_rotation(cam, look_at)
unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, look)
log("camera set")

packages = []
seen_pkg = set()
for actor in [scene] + rel:
    try:
        package = actor.get_outermost()
        name = package.get_name()
    except Exception:
        continue
    if name in seen_pkg:
        continue
    seen_pkg.add(name)
    packages.append(package)
log("packages %d" % len(packages))

saved = False
try:
    saved = bool(unreal.EditorLoadingAndSavingUtils.save_packages(packages, True))
    log("save_packages %s" % saved)
except Exception as exc:
    log("save_packages %s" % exc)
try:
    level_ok = bool(unreal.EditorLoadingAndSavingUtils.save_current_level())
    log("save_current_level %s" % level_ok)
except Exception as exc:
    log("save_current_level %s" % exc)
try:
    dirty_ok = bool(unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True))
    log("save_dirty_packages %s" % dirty_ok)
except Exception as exc:
    log("save_dirty_packages %s" % exc)

log("loaded_after %d" % len(actors_sub().get_all_level_actors()))
log("DONE saved=%s" % saved)
