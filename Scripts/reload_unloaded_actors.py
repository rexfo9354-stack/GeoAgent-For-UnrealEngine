# -*- coding: utf-8 -*-
"""Load data layers and world-partition actors that the editor left unloaded."""
import unreal

OUT = r"D:/UrealEngie/gameBaseFatapro/Saved/reload_actors.txt"
NEAR_CM = 2000000.0  # 20 km around the Cesium origin
lines = []


def log(msg):
    lines.append(str(msg))
    unreal.log("RELOAD " + str(msg))


def flush():
    open(OUT, "w", encoding="utf-8").write("\n".join(lines))


def spatially_loaded(desc):
    for name in ("is_spatially_loaded", "b_is_spatially_loaded"):
        if hasattr(desc, name):
            return bool(getattr(desc, name))
    try:
        return bool(desc.get_editor_property("is_spatially_loaded"))
    except Exception:
        return True


def bounds_center(desc):
    bounds = desc.bounds
    try:
        return (bounds.min + bounds.max) * 0.5
    except Exception:
        return None


def actor_guid(actor):
    for name in ("get_actor_guid",):
        fn = getattr(actor, name, None)
        if callable(fn):
            try:
                return str(fn())
            except Exception:
                pass
    try:
        return str(actor.get_editor_property("actor_guid"))
    except Exception:
        return ""


layers = unreal.get_editor_subsystem(unreal.DataLayerEditorSubsystem).get_all_data_layers()
turned_on = []
for layer in layers:
    loaded = None
    try:
        loaded = bool(layer.get_editor_property("is_loaded_in_editor"))
    except Exception as exc:
        loaded = "err:%s" % exc
    log("layer %s loaded=%s" % (layer.get_name(), loaded))
    if loaded is False:
        turned_on.append(layer)

subsystem = unreal.get_editor_subsystem(unreal.DataLayerEditorSubsystem)
if layers:
    try:
        subsystem.set_data_layers_visibility(layers, True)
    except Exception as exc:
        log("visibility %s" % exc)
if turned_on:
    subsystem.set_data_layers_is_loaded_in_editor(turned_on, True, True)
    log("data layers switched on %d" % len(turned_on))
flush()

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
if isinstance(result, tuple):
    descs = result[-1]
else:
    descs = result
log("descs %s" % (len(descs) if descs is not None else "none"))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
loaded_guids = set()
for actor in actors:
    guid = actor_guid(actor)
    if guid:
        loaded_guids.add(guid)
log("loaded_actors %d guid_known %d" % (len(actors), len(loaded_guids)))

to_load = []
far = 0
already = 0
for desc in descs or []:
    guid = desc.guid
    if str(guid) in loaded_guids:
        already += 1
        continue
    center = bounds_center(desc)
    keep = not spatially_loaded(desc)
    if center is not None and abs(center.x) <= NEAR_CM and abs(center.y) <= NEAR_CM and abs(center.z) <= NEAR_CM:
        keep = True
    if keep:
        to_load.append(guid)
    else:
        far += 1

log("already %d to_load %d left_far %d" % (already, len(to_load), far))
flush()

library = unreal.WorldPartitionBlueprintLibrary
for index in range(0, len(to_load), 500):
    batch = to_load[index:index + 500]
    library.load_actors(batch)
    library.pin_actors(batch)
    log("batch %d/%d" % (index + len(batch), len(to_load)))
    flush()

after = len(unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors())
log("READY loaded_actors %d" % after)
flush()
