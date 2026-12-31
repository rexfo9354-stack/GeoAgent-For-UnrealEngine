# -*- coding: utf-8 -*-
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\poi_probe.txt"
lines = []
assets = []
for root in ("/Game/GameBase", "/Game/POI", "/Game/UI", "/Game/Blueprints"):
    try:
        assets.extend(unreal.EditorAssetLibrary.list_assets(root, recursive=True))
    except Exception as exc:
        lines.append("list %s %s" % (root, exc))
poi_assets = [item for item in assets if "POI" in item.upper()]
lines.append("ASSETS %d" % len(poi_assets))
for item in poi_assets[:40]:
    lines.append("ASSET %s" % item)

subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
found = 0
for actor in subsystem.get_all_level_actors():
    label = actor.get_actor_label() or ""
    cls = actor.get_class().get_name()
    if "POI" not in label.upper() and "POI" not in cls.upper():
        continue
    found += 1
    if found > 6:
        continue
    loc = actor.get_actor_location()
    lines.append("ACTOR %s class %s path %s loc %.0f %.0f %.0f" % (
        label, cls, actor.get_class().get_path_name(), loc.x, loc.y, loc.z))
    names = [name for name in dir(actor) if not name.startswith("_")]
    lines.append("DIR %s" % ", ".join(names[:80]))
    for name in names:
        low = name.lower()
        if not any(key in low for key in ("text", "title", "name", "label", "poi", "content", "info", "icon", "color", "scale")):
            continue
        try:
            value = getattr(actor, name)
        except Exception:
            continue
        if callable(value):
            lines.append("FN %s" % name)
        else:
            lines.append("PROP %s = %s" % (name, value))
open(STATUS, "w", encoding="utf-8").write("\n".join(lines) + "\nfound %d\n" % found)
unreal.log("POIPROBE found %d assets %d" % (found, len(poi_assets)))
