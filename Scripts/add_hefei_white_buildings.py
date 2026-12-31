# -*- coding: utf-8 -*-
"""Overlay Cesium OSM building massing (white-model tiles) for Hefei."""
import unreal

OSM_BUILDINGS = 96188
PHOTOREAL = 2275207


def _ion_id(actor):
    try:
        return int(actor.get_ion_asset_id())
    except Exception:
        try:
            return int(actor.get_editor_property("ion_asset_id"))
        except Exception:
            return None


def main():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    try:
        world.get_world_settings().set_editor_property("enable_world_bounds_checks", False)
        unreal.log("WHITE_MODEL world bounds checks off")
    except Exception as exc:
        unreal.log_warning("WHITE_MODEL bounds: %s" % exc)

    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    existing = None
    terrain = None
    for actor in actors:
        if actor.get_class().get_name() != "Cesium3DTileset":
            continue
        label = actor.get_actor_label()
        asset_id = _ion_id(actor)
        unreal.log("WHITE_MODEL TILESET %s id %s" % (label, asset_id))
        if asset_id == 1:
            terrain = actor
        if asset_id == OSM_BUILDINGS or label == "HefeiBuildingWhiteModel":
            existing = actor
        if asset_id == PHOTOREAL or "Photorealistic" in label:
            try:
                actor.set_editor_property("suspend_update", True)
            except Exception as exc:
                unreal.log_warning("WHITE_MODEL suspend photoreal: %s" % exc)
            actor.set_actor_hidden_in_game(True)
            actor.set_is_temporarily_hidden_in_editor(True)
            unreal.log("WHITE_MODEL hid photoreal %s" % label)

    if existing is None:
        subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        existing = subsystem.spawn_actor_from_class(
            unreal.Cesium3DTileset, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator()
        )
        existing.set_actor_label("HefeiBuildingWhiteModel")
        unreal.log("WHITE_MODEL spawned")

    if terrain is not None:
        try:
            server = terrain.get_editor_property("cesium_ion_server")
            if server:
                existing.set_editor_property("cesium_ion_server", server)
        except Exception as exc:
            unreal.log_warning("WHITE_MODEL ion server: %s" % exc)

    try:
        existing.set_editor_property("tileset_source", unreal.TilesetSource.FROM_CESIUM_ION)
    except Exception as exc:
        unreal.log_warning("WHITE_MODEL source: %s" % exc)
    existing.set_editor_property("ion_asset_id", OSM_BUILDINGS)
    existing.set_editor_property("maximum_screen_space_error", 16.0)
    existing.set_editor_property("suspend_update", False)
    existing.set_actor_hidden_in_game(False)
    existing.set_is_temporarily_hidden_in_editor(False)
    try:
        existing.refresh_tileset()
        unreal.log("WHITE_MODEL refreshed")
    except Exception as exc:
        unreal.log_warning("WHITE_MODEL refresh: %s" % exc)

    unreal.log("WHITE_MODEL READY id %s" % _ion_id(existing))
    try:
        unreal.EditorLoadingAndSavingUtils.save_current_level()
        unreal.log("WHITE_MODEL SAVED")
    except Exception as exc:
        unreal.log_warning("WHITE_MODEL save: %s" % exc)


main()
