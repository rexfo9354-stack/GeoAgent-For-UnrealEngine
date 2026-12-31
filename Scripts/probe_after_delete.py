# -*- coding: utf-8 -*-
import unreal
OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_after_delete_status.txt"
open(OUT, "w", encoding="utf-8").write("")

def log(msg):
    unreal.log("PROBE_DEL " + str(msg))
    open(OUT, "a", encoding="utf-8").write(str(msg) + "\n")

sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
actors = list(sub.get_all_level_actors())
log("loaded_actors %d" % len(actors))
geo = unreal.CesiumGeoreference.get_default_georeference(
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
)
o = geo.get_origin_longitude_latitude_height()
log("georef %.5f %.5f %.1f label=%s" % (o.x, o.y, o.z, geo.get_actor_label()))
counts = {}
samples = []
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
    except Exception:
        label = ""
    cls = actor.get_class().get_name()
    counts[cls] = counts.get(cls, 0) + 1
    low = label.lower()
    if "new_scene" in low or "Datasmith" in cls or "shushan" in low or "hefei" in low:
        loc = actor.get_actor_location()
        samples.append("%s|%s|%.1f,%.1f,%.1f" % (cls, label, loc.x, loc.y, loc.z))
log("counts %s" % counts)
for row in samples[:40]:
    log("sample %s" % row)
# asset exists?
for path in (
    "/Game/CesiumData/hefei_building/new_scene2/new_scene2",
    "/Game/hefeiCity/new_scene/new_scene",
    "/Game/hefeiCity/new_scene",
):
    log("asset %s exists=%s" % (path, unreal.EditorAssetLibrary.does_asset_exist(path)))
log("DONE")
