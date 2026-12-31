# -*- coding: utf-8 -*-
"""Point the Hefei white-model tileset at the local GlobalBuildingAtlas 3D Tiles."""
import unreal

TILESET_URL = "file:///E:/GBA/hefei_tiles/tileset.json"
LABEL = "HefeiBuildingWhiteModel"


def main():
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    target = None
    for actor in actors:
        if actor.get_class().get_name() != "Cesium3DTileset":
            continue
        if actor.get_actor_label() == LABEL:
            target = actor
            break
    if target is None:
        target = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
            unreal.Cesium3DTileset, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator()
        )
        target.set_actor_label(LABEL)
        unreal.log("GBA spawned tileset")

    target.set_editor_property("tileset_source", unreal.TilesetSource.FROM_URL)
    target.set_editor_property("url", TILESET_URL)
    target.set_editor_property("maximum_screen_space_error", 16.0)
    target.set_editor_property("suspend_update", False)
    # Required for CesiumVegetation Building occupancy exclusion (column ray hits roofs).
    for prop in ("create_physics_meshes", "CreatePhysicsMeshes"):
        try:
            target.set_editor_property(prop, True)
            unreal.log("GBA CreatePhysicsMeshes=true via %s" % prop)
            break
        except Exception:
            continue
    target.set_actor_hidden_in_game(False)
    target.set_is_temporarily_hidden_in_editor(False)
    try:
        target.refresh_tileset()
    except Exception as exc:
        unreal.log_warning("GBA refresh: %s" % exc)
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    unreal.log("GBA READY %s" % TILESET_URL)


if __name__ == "__main__":
    main()
