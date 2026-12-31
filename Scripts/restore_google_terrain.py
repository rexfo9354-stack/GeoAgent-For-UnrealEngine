# -*- coding: utf-8 -*-
"""Show Cesium World Terrain and Google Photorealistic 3D Tiles again.

Does not touch OSM buildings, GBA tiles, fog, or the aerial map.
"""
import unreal

TERRAIN = 1
PHOTOREAL = 2275207
OUT = r"D:/UrealEngie/gameBaseFatapro/Saved/restore_globe.txt"
lines = []


def log(msg):
    lines.append(msg)
    unreal.log(msg)


def ion_id(actor):
    try:
        return int(actor.get_ion_asset_id())
    except Exception:
        try:
            return int(actor.get_editor_property("ion_asset_id"))
        except Exception:
            return None


def editor_hidden(actor):
    try:
        return bool(actor.is_temporarily_hidden_in_editor())
    except Exception:
        return None


def prop(obj, name, default=None):
    try:
        return obj.get_editor_property(name)
    except Exception:
        return default


def overlay_text(actor):
    found = []
    try:
        comps = actor.get_components_by_class(unreal.ActorComponent)
    except Exception:
        comps = []
    for comp in comps:
        name = comp.get_class().get_name()
        if "Raster" not in name and "Overlay" not in name:
            continue
        found.append("%s:%s" % (name, prop(comp, "ion_asset_id", "")))
    return ",".join(found)


def describe(actor):
    log(
        "GLOBE before label=%s ion=%s editorHidden=%s gameHidden=%s suspend=%s overlays=%s"
        % (
            actor.get_actor_label(),
            ion_id(actor),
            editor_hidden(actor),
            actor.hidden,
            prop(actor, "suspend_update"),
            overlay_text(actor),
        )
    )


def show(actor):
    was_hidden = bool(editor_hidden(actor)) or bool(actor.hidden)
    suspended = bool(prop(actor, "suspend_update"))
    actor.set_is_temporarily_hidden_in_editor(False)
    actor.set_actor_hidden_in_game(False)
    try:
        actor.set_editor_property("suspend_update", False)
    except Exception as exc:
        log("GLOBE suspend %s %s" % (actor.get_actor_label(), exc))
    if was_hidden or suspended:
        try:
            actor.refresh_tileset()
            log("GLOBE refresh %s" % actor.get_actor_label())
        except Exception as exc:
            log("GLOBE refresh failed %s %s" % (actor.get_actor_label(), exc))
    return was_hidden or suspended


def want(actor):
    label = actor.get_actor_label() or ""
    asset = ion_id(actor)
    if asset == TERRAIN or "World Terrain" in label:
        return "terrain"
    if asset == PHOTOREAL or "Photorealistic" in label or label.startswith("Google"):
        return "google"
    return ""


def spawn(label, asset_id, server):
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
        unreal.Cesium3DTileset, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0)
    )
    actor.set_actor_label(label)
    if server:
        try:
            actor.set_editor_property("cesium_ion_server", server)
        except Exception as exc:
            log("GLOBE ion server %s" % exc)
    try:
        actor.set_editor_property("tileset_source", unreal.TilesetSource.FROM_CESIUM_ION)
    except Exception as exc:
        log("GLOBE source %s" % exc)
    actor.set_editor_property("ion_asset_id", asset_id)
    log("GLOBE spawned %s id %s" % (label, asset_id))
    return actor


def main():
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    tiles = [a for a in actors if a.get_class().get_name() == "Cesium3DTileset"]
    log("GLOBE tilesets %d" % len(tiles))
    server = None
    found = {"terrain": None, "google": None}
    for actor in tiles:
        describe(actor)
        kind = want(actor)
        if kind and found[kind] is None:
            found[kind] = actor
        if server is None:
            server = prop(actor, "cesium_ion_server")

    if found["terrain"] is None:
        found["terrain"] = spawn("Cesium World Terrain", TERRAIN, server)
    if found["google"] is None:
        found["google"] = spawn("Google Photorealistic 3D Tiles", PHOTOREAL, server)

    changed = False
    for actor in found.values():
        changed = show(actor) or changed
        log(
            "GLOBE after label=%s ion=%s editorHidden=%s gameHidden=%s suspend=%s"
            % (
                actor.get_actor_label(),
                ion_id(actor),
                editor_hidden(actor),
                actor.hidden,
                prop(actor, "suspend_update"),
            )
        )

    if changed:
        try:
            unreal.EditorLoadingAndSavingUtils.save_current_level()
            log("GLOBE SAVED")
        except Exception as exc:
            log("GLOBE save %s" % exc)
    else:
        log("GLOBE already visible")
    log("GLOBE READY")
    open(OUT, "w", encoding="utf-8").write("\n".join(lines))


if __name__ == "__main__":
    main()
