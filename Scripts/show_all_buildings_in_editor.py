# -*- coding: utf-8 -*-
"""Load and pin every city building so the editor displays all of them."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\show_all_buildings_status.txt"
BATCH = 400


def log(msg):
    unreal.log("SHOW_ALL_BLDG " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def collect_building_guids():
    result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
    descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
    guids = []
    meshes = 0
    roots = 0
    for desc in descs:
        label = str(desc.label or "")
        cls = desc.native_class.get_name() if desc.native_class else ""
        if not label.startswith("Shape"):
            continue
        if label.endswith("_Root") or cls == "Actor":
            roots += 1
            guids.append(desc.guid)
        elif cls == "StaticMeshActor":
            meshes += 1
            guids.append(desc.guid)
    return guids, meshes, roots


def count_loaded():
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    meshes = 0
    roots = 0
    hidden = 0
    visible_mesh = 0
    for actor in actors:
        try:
            label = actor.get_actor_label() or ""
            cls = actor.get_class().get_name()
        except Exception:
            continue
        if label.startswith("Shape") and label.endswith("_Root"):
            roots += 1
        elif label.startswith("Shape") and cls == "StaticMeshActor":
            meshes += 1
            hidden_now = False
            try:
                hidden_now = bool(actor.is_hidden_ed() or actor.is_temporarily_hidden_in_editor())
            except Exception:
                hidden_now = False
            if hidden_now:
                hidden += 1
            else:
                try:
                    if actor.get_actor_enable_collision() or True:
                        visible_mesh += 1
                except Exception:
                    visible_mesh += 1
    return len(actors), meshes, roots, hidden, visible_mesh


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
log("world %s" % (world.get_path_name() if world else "none"))

guids, mesh_descs, root_descs = collect_building_guids()
log("targets %d mesh_descs %d root_descs %d" % (len(guids), mesh_descs, root_descs))

library = unreal.WorldPartitionBlueprintLibrary
for index in range(0, len(guids), BATCH):
    batch = guids[index:index + BATCH]
    library.load_actors(batch)
    library.pin_actors(batch)
    done = index + len(batch)
    if done == len(guids) or done % 2000 < BATCH:
        log("progress %d/%d" % (done, len(guids)))

loaded_actors, loaded_mesh, loaded_root, hidden_mesh, visible_mesh = count_loaded()
log("after loaded_actors %d loaded_shape_mesh %d loaded_shape_root %d hidden_mesh %d visible_mesh %d" % (
    loaded_actors, loaded_mesh, loaded_root, hidden_mesh, visible_mesh
))
if loaded_mesh >= mesh_descs and loaded_root >= root_descs and hidden_mesh == 0:
    log("READY all buildings loaded")
else:
    log("READY incomplete")
