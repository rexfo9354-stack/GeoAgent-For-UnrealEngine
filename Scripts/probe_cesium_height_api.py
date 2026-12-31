# -*- coding: utf-8 -*-
"""Inspect Cesium Python APIs and sample a few terrain heights."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_cesium_height_api.txt"


def log(msg):
    unreal.log("CESIUM_H " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

# Global unreal module names related to Cesium
names = [name for name in dir(unreal) if "Cesium" in name or "cesium" in name]
log("unreal_cesium_types %d" % len(names))
for name in names:
    log("type %s" % name)

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
terrain = None
google = None
georef = None
sample_mesh = None
for actor in actors:
    cls = actor.get_class().get_name()
    label = actor.get_actor_label() or ""
    if cls == "Cesium3DTileset" and "Terrain" in label:
        terrain = actor
    elif cls == "Cesium3DTileset":
        google = actor
    elif cls == "CesiumGeoreference":
        georef = actor
    elif sample_mesh is None and label.startswith("Shape") and cls == "StaticMeshActor":
        sample_mesh = actor

for tileset, tag in ((terrain, "terrain"), (google, "google")):
    if not tileset:
        log("%s missing" % tag)
        continue
    methods = [name for name in dir(tileset) if "sample" in name.lower() or "height" in name.lower() or "tick" in name.lower()]
    log("%s_methods %s" % (tag, ",".join(methods)))
    for prop in ("ion_asset_id", "url", "suspend_update", "enable_Frustum_culling"):
        try:
            log("%s %s=%s" % (tag, prop, tileset.get_editor_property(prop)))
        except Exception as exc:
            log("%s %s ERR %s" % (tag, prop, exc))

if sample_mesh and georef:
    loc = sample_mesh.get_actor_location()
    llh = georef.transform_unreal_to_longitude_latitude_height(loc)
    log("sample %s llh %.8f,%.8f,%.3f loc %.1f,%.1f,%.1f" % (
        sample_mesh.get_actor_label(), llh.x, llh.y, llh.z, loc.x, loc.y, loc.z
    ))

# Try async action class
for cls_name in (
    "CesiumSampleHeightMostDetailedAsyncAction",
    "Cesium3DTileset",
):
    cls = getattr(unreal, cls_name, None)
    log("class %s %s" % (cls_name, cls))
    if cls:
        log("class_methods %s" % ",".join([n for n in dir(cls) if "sample" in n.lower() or "height" in n.lower()]))

log("DONE")
