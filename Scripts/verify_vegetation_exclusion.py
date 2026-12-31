# -*- coding: utf-8 -*-
"""
Verify CesiumVegetation planting exclusion for GameMap:
  - Building white model (HefeiBuildingWhiteModel / GBA offline 3D Tiles)
  - Terrain raster overlay (2D imagery — not ray-excluded)
  - Photorealistic / city mesh (elevated-hit exclusion)

Run in UE Editor Python console:
  py "D:/UrealEngie/gameBaseFatapro/Scripts/verify_vegetation_exclusion.py"
"""
from __future__ import annotations

import unreal

BUILDING_KEYWORDS = (
    "Building",
    "Buildings",
    "WhiteModel",
    "White Model",
    "OSM",
    "CityGML",
    "3DBuilding",
    "BIM",
    "HefeiBuilding",
    "HefeiBuildingWhiteModel",
    "GBA",
    "GlobalBuildingAtlas",
    "hefei_tiles",
    "建筑",
    "白模",
    "楼",
)
IMAGERY_KEYWORDS = (
    "Photogrammetry",
    "Photorealistic",
    "Google Photorealistic",
    "GooglePhotorealistic",
    "BingMaps",
    "CityMesh",
    "Mesh3D",
    "OfflineImagery",
    "Offline Imagery",
    "RasterOverlay",
    "倾斜摄影",
    "实景三维",
    "离线影像",
    "离线三维",
)
ROAD_KEYWORDS = ("Road", "Roads", "Street", "Highway", "路网", "道路")
WATER_KEYWORDS = ("Water", "Lake", "River", "水面", "水域")
EXCLUSION_ION_IDS = {2275207, 96188}
WHITE_MODEL_LABEL = "HefeiBuildingWhiteModel"
GBA_URL = "file:///E:/GBA/hefei_tiles/tileset.json"


def _ion_id(actor):
    try:
        return int(actor.get_ion_asset_id())
    except Exception:
        try:
            return int(actor.get_editor_property("ion_asset_id"))
        except Exception:
            return 0


def _url(actor):
    try:
        return str(actor.get_editor_property("url") or "")
    except Exception:
        return ""


def _name_hits(text, keywords):
    low = text.lower()
    return [k for k in keywords if k.lower() in low]


def classify(actor):
    ion = _ion_id(actor)
    label = actor.get_actor_label()
    url = _url(actor)
    combined = "%s %s" % (label, url)

    if ion == 1 or "WorldTerrain" in combined or "World Terrain" in combined:
        return "Terrain"
    if ion == 2275207 or _name_hits(combined, IMAGERY_KEYWORDS):
        return "ImageryOrCityMesh"
    if _name_hits(combined, WATER_KEYWORDS):
        return "Water"
    if _name_hits(combined, ROAD_KEYWORDS):
        return "Road"
    if ion == 96188 or _name_hits(combined, BUILDING_KEYWORDS):
        return "Building"
    if ion in EXCLUSION_ION_IDS:
        return "ImageryOrCityMesh"
    return "Unknown"


def _get_physics(actor):
    for prop in ("create_physics_meshes", "CreatePhysicsMeshes"):
        try:
            return bool(actor.get_editor_property(prop))
        except Exception:
            continue
    return None


def _set_physics(actor, enabled):
    for prop in ("create_physics_meshes", "CreatePhysicsMeshes"):
        try:
            actor.set_editor_property(prop, enabled)
            return True
        except Exception:
            continue
    return False


def _overlay_summary(actor):
    names = []
    try:
        for comp in actor.get_components_by_class(unreal.ActorComponent):
            cname = comp.get_class().get_name()
            if "RasterOverlay" in cname or "Imagery" in cname:
                names.append(cname)
    except Exception:
        pass
    return names


def main():
    unreal.log("=== CesiumVegetation exclusion verify ===")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    tilesets = [a for a in actors if a.get_class().get_name() == "Cesium3DTileset"]
    mvps = [a for a in actors if a.get_class().get_name() == "CVVegetationMVP"]

    white = None
    excluded_kinds = {"Building", "Road", "Water", "ImageryOrCityMesh"}
    imagery_path = "unknown"

    for ts in tilesets:
        kind = classify(ts)
        ion = _ion_id(ts)
        url = _url(ts)
        physics = _get_physics(ts)
        overlays = _overlay_summary(ts)
        excluded = kind in excluded_kinds or ion in EXCLUSION_ION_IDS
        unreal.log(
            "TILESET label=%s kind=%s ion=%s physics=%s excluded=%s url=%s overlays=%s"
            % (ts.get_actor_label(), kind, ion, physics, excluded, url, overlays)
        )
        if ts.get_actor_label() == WHITE_MODEL_LABEL or "hefei_tiles" in url or ion == 96188:
            white = ts
            imagery_path = "3d_building_tiles"
        if kind == "Terrain" and overlays:
            if imagery_path == "unknown":
                imagery_path = "2d_raster_on_terrain"
            elif imagery_path == "3d_building_tiles":
                imagery_path = "mixed_3d_buildings_plus_2d_raster"
        if kind == "ImageryOrCityMesh":
            if imagery_path.startswith("2d"):
                imagery_path = "mixed_2d_raster_plus_3d_citymesh"
            elif imagery_path == "unknown":
                imagery_path = "3d_citymesh"

    if white is None:
        unreal.log_warning("White model tileset not found; expected label %s" % WHITE_MODEL_LABEL)
    else:
        phys = _get_physics(white)
        if phys is not True:
            if _set_physics(white, True):
                unreal.log("Enabled CreatePhysicsMeshes on %s" % white.get_actor_label())
                try:
                    white.refresh_tileset()
                except Exception as exc:
                    unreal.log_warning("refresh_tileset: %s" % exc)
            else:
                unreal.log_warning("Could not set CreatePhysicsMeshes on white model")
        else:
            unreal.log("White model CreatePhysicsMeshes already true")
        if not _url(white) and GBA_URL:
            try:
                white.set_editor_property("tileset_source", unreal.TilesetSource.FROM_URL)
                white.set_editor_property("url", GBA_URL)
                unreal.log("Restored GBA URL on white model")
            except Exception as exc:
                unreal.log_warning("URL restore failed: %s" % exc)

    if not mvps:
        unreal.log_warning("No CVVegetationMVP in level")
    for mvp in mvps:
        unreal.log("MVP actor=%s" % mvp.get_actor_label())
        for prop, default in (
            ("b_exclude_buildings", True),
            ("b_exclude_roads", True),
            ("b_exclude_water", True),
            ("b_auto_discover_exclusion_tilesets", True),
            ("b_auto_enable_physics_on_exclusion_tilesets", True),
            ("b_use_semantic_mask", False),
        ):
            try:
                val = mvp.get_editor_property(prop)
            except Exception:
                # CamelCase fallback
                camel = "".join(p.title() for p in prop.split("_"))
                camel = camel[0].lower() + camel[1:] if camel else prop
                try:
                    val = mvp.get_editor_property(camel)
                except Exception:
                    val = "<missing>"
            unreal.log("  %s=%s" % (prop, val))

        try:
            mvp.diagnose_and_refresh_exclusion_tilesets()
            unreal.log("Called DiagnoseAndRefreshExclusionTilesets on %s" % mvp.get_actor_label())
        except Exception:
            try:
                unreal.SystemLibrary.execute_console_command(
                    None, "N/A"
                )
            except Exception:
                pass
            # Blueprint/UFUNCTION Python name variants
            for fn in (
                "diagnose_and_refresh_exclusion_tilesets",
                "DiagnoseAndRefreshExclusionTilesets",
            ):
                try:
                    getattr(mvp, fn)()
                    unreal.log("Called %s" % fn)
                    break
                except Exception as exc:
                    last = exc
            else:
                unreal.log_warning("DiagnoseAndRefreshExclusionTilesets failed: %s" % last)

        try:
            discovered = mvp.get_editor_property("discovered_exclusion_tilesets")
            unreal.log("  DiscoveredExclusionTilesets count=%s" % (len(discovered) if discovered else 0))
        except Exception:
            try:
                discovered = mvp.get_editor_property("DiscoveredExclusionTilesets")
                unreal.log("  DiscoveredExclusionTilesets count=%s" % (len(discovered) if discovered else 0))
            except Exception as exc:
                unreal.log_warning("  read DiscoveredExclusionTilesets: %s" % exc)

    unreal.log("IMAGERY_PATH_DECISION=%s" % imagery_path)
    if imagery_path in ("3d_building_tiles", "mixed_3d_buildings_plus_2d_raster"):
        unreal.log(
            "PATH: Use Building occupancy exclusion for GBA white model "
            "(CreatePhysicsMeshes + bExcludeBuildings). "
            "Terrain CesiumIonRasterOverlay is 2D — ray exclusion cannot see roofs in imagery; "
            "enable SemanticMask only if you need land-cover bans from the raster."
        )
    elif imagery_path == "2d_raster_on_terrain":
        unreal.log(
            "PATH: 2D raster only — enable bUseSemanticMask with an RGB land-cover mask "
            "aligned to lon/lat. Geometry exclusion alone will not skip roofs drawn in imagery."
        )
    elif "citymesh" in imagery_path:
        unreal.log(
            "PATH: 3D city/photoreal mesh — elevated CityMesh hits reject planting; "
            "keep CreatePhysicsMeshes on if exclusion rays must hit facades/roofs."
        )

    unreal.log(
        "PLANT_LOG_CHECK: After Generate, filter Output Log for "
        "'[CesiumVegetation] Vegetation planted' and 'RejectReason top:' "
        "(expect Building:HefeiBuildingWhiteModel when painting over white-model footprints)."
    )
    unreal.log("=== exclusion verify done ===")


if __name__ == "__main__":
    main()
