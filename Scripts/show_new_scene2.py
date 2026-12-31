# -*- coding: utf-8 -*-
"""Load, pin, unhide, and frame the new_scene2 Datasmith city buildings."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\show_new_scene2_status.txt"
LABEL = "new_scene2"
BATCH = 400
NEAR_CM = 800000.0


def log(msg):
    unreal.log("SHOW_SCENE2 " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def guid_text(value):
    return str(value).replace("{", "").replace("}", "").upper()


def desc_label(desc):
    for name in ("label", "actor_label"):
        if hasattr(desc, name):
            try:
                value = getattr(desc, name)
                if value:
                    return str(value)
            except Exception:
                pass
    try:
        return str(desc.get_editor_property("label"))
    except Exception:
        return ""


def desc_class(desc):
    native = getattr(desc, "native_class", None)
    if native is not None:
        try:
            return native.get_name()
        except Exception:
            return str(native)
    return ""


def desc_center(desc):
    bounds = getattr(desc, "bounds", None)
    if bounds is None:
        return None
    try:
        return (bounds.min + bounds.max) * 0.5
    except Exception:
        return None


def actor_guid(actor):
    for name in ("get_actor_guid",):
        fn = getattr(actor, name, None)
        if callable(fn):
            try:
                return guid_text(fn())
            except Exception:
                pass
    try:
        return guid_text(actor.get_editor_property("actor_guid"))
    except Exception:
        return ""


def get_descs():
    result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
    if isinstance(result, tuple):
        return result[-1] or []
    return result or []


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
    if scene is None:
        return []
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


def mesh_path(actor):
    try:
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
        if comp and comp.static_mesh:
            return comp.static_mesh.get_path_name().replace("\\", "/")
    except Exception:
        pass
    return ""


def unhide(actor):
    try:
        actor.set_is_temporarily_hidden_in_editor(False)
    except Exception:
        pass
    try:
        actor.set_actor_hidden_in_game(False)
    except Exception:
        pass
    try:
        actor.set_editor_property("hidden", False)
    except Exception:
        pass


def load_and_pin(guids):
    library = unreal.WorldPartitionBlueprintLibrary
    loaded = 0
    unique = []
    seen = set()
    for guid in guids:
        key = guid_text(guid)
        if not key or key in seen:
            continue
        seen.add(key)
        unique.append(guid)
    for index in range(0, len(unique), BATCH):
        batch = unique[index:index + BATCH]
        try:
            library.load_actors(batch)
        except Exception as exc:
            log("load_batch_fail %s" % exc)
        try:
            library.pin_actors(batch)
        except Exception as exc:
            log("pin_batch_fail %s" % exc)
        loaded += len(batch)
        if loaded == len(batch) or loaded % 2000 < BATCH:
            log("progress %d/%d" % (loaded, len(unique)))
    return len(unique)


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
log("world %s" % (world.get_path_name() if world else "none"))

layers = []
try:
    layers = unreal.get_editor_subsystem(unreal.DataLayerEditorSubsystem).get_all_data_layers()
except Exception as exc:
    log("datalayers %s" % exc)
if layers:
    try:
        unreal.get_editor_subsystem(unreal.DataLayerEditorSubsystem).set_data_layers_visibility(layers, True)
        unloaded_layers = []
        for layer in layers:
            try:
                if not bool(layer.get_editor_property("is_loaded_in_editor")):
                    unloaded_layers.append(layer)
            except Exception:
                pass
        if unloaded_layers:
            unreal.get_editor_subsystem(unreal.DataLayerEditorSubsystem).set_data_layers_is_loaded_in_editor(
                unloaded_layers, True, True
            )
            log("datalayers_on %d" % len(unloaded_layers))
        else:
            log("datalayers %d" % len(layers))
    except Exception as exc:
        log("datalayers_set %s" % exc)

loaded_now = actors_sub().get_all_level_actors()
log("loaded_actors_before %d" % len(loaded_now))
loaded_guids = set()
for actor in loaded_now:
    guid = actor_guid(actor)
    if guid:
        loaded_guids.add(guid)

descs = get_descs()
log("descs %d" % len(descs))

scene = find_scene()
handle = None
if scene is not None:
    handle = scene.get_actor_location()
    log("scene_loaded loc=%.1f,%.1f,%.1f related=%d" % (handle.x, handle.y, handle.z, len(related(scene))))
else:
    log("scene_not_loaded")

to_load = []
shape_descs = 0
scene_descs = 0
near_descs = 0
for desc in descs:
    label = desc_label(desc)
    cls = desc_class(desc)
    guid = getattr(desc, "guid", None)
    if guid is None:
        continue
    match = False
    if label == LABEL or cls == "DatasmithSceneActor":
        match = True
        scene_descs += 1
        center = desc_center(desc)
        if handle is None and center is not None and label == LABEL:
            handle = center
    elif label.startswith("Shape"):
        match = True
        shape_descs += 1
    else:
        center = desc_center(desc)
        if handle is not None and center is not None:
            dx = abs(center.x - handle.x)
            dy = abs(center.y - handle.y)
            dz = abs(center.z - handle.z)
            if dx <= NEAR_CM and dy <= NEAR_CM and dz <= NEAR_CM and cls in (
                "StaticMeshActor",
                "Actor",
            ):
                if label.startswith("Shape") or "new_scene2" in label.lower():
                    match = True
                    near_descs += 1
    if match and guid_text(guid) not in loaded_guids:
        to_load.append(guid)

log("match scene=%d shape=%d near=%d to_load=%d" % (scene_descs, shape_descs, near_descs, len(to_load)))
loaded_n = load_and_pin(to_load) if to_load else 0
log("requested_load %d" % loaded_n)

scene = find_scene()
if scene is None:
    log("FAIL no new_scene2 after load")
    raise RuntimeError("missing new_scene2")

unhide(scene)
handle = scene.get_actor_location()
rel = related(scene)
log("scene loc=%.1f,%.1f,%.1f related=%d" % (handle.x, handle.y, handle.z, len(rel)))

rel_guids = []
visible = 0
hidden = 0
for actor in rel:
    unhide(actor)
    guid = actor_guid(actor)
    if guid:
        rel_guids.append(guid)
    try:
        if actor.is_hidden_ed():
            hidden += 1
        else:
            visible += 1
    except Exception:
        visible += 1
if rel_guids:
    load_and_pin(rel_guids)

extra = 0
sx = sy = sz = 0.0
n = 0
samples = []
for actor in actors_sub().get_all_level_actors():
    path = mesh_path(actor)
    label = ""
    try:
        label = actor.get_actor_label() or ""
    except Exception:
        pass
    if actor == scene or actor in rel:
        pass
    elif "/hefei_building/new_scene2/" in path or "/new_scene2/" in path or label.startswith("Shape"):
        unhide(actor)
        extra += 1
    else:
        continue
    try:
        loc = actor.get_actor_location()
    except Exception:
        continue
    if actor == scene:
        continue
    sx += loc.x
    sy += loc.y
    sz += loc.z
    n += 1
    if len(samples) < 4:
        samples.append("%s %.1f,%.1f,%.1f" % (label, loc.x, loc.y, loc.z))

center = handle
if n > 0:
    center = unreal.Vector(sx / n, sy / n, sz / n)
log("models n=%d extra=%d visible=%d hidden=%d center=%.1f,%.1f,%.1f" % (n, extra, visible, hidden, center.x, center.y, center.z))
for sample in samples:
    log("sample %s" % sample)

look_at = center
cam = unreal.Vector(look_at.x, look_at.y - 180000.0, look_at.z + 120000.0)
look = unreal.MathLibrary.find_look_at_rotation(cam, look_at)
try:
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, look)
    log("camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))
except Exception as exc:
    log("camera %s" % exc)

after = len(actors_sub().get_all_level_actors())
log("loaded_actors_after %d" % after)
log("DONE")
