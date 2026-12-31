# -*- coding: utf-8 -*-
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\poi5_probe.txt"
lines = []
subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
target = None
labels = []
for actor in subsystem.get_all_level_actors():
    label = actor.get_actor_label() or ""
    if actor.get_class().get_name() != "BP_POI_C":
        continue
    labels.append(label)
    if label == "BP_POI5":
        target = actor
lines.append("labels " + ", ".join(labels))
if target is None:
    lines.append("MISSING BP_POI5")
else:
    loc = target.get_actor_location()
    scale = target.get_actor_scale3d()
    lines.append("loc %.1f %.1f %.1f scale %.2f %.2f %.2f" % (loc.x, loc.y, loc.z, scale.x, scale.y, scale.z))
    for name in (
        "display", "text_style", "status_icons", "camera", "editor_sprite",
        "marker_kind", "marker_layer", "poi_id", "title", "subtitle",
    ):
        try:
            value = target.get_editor_property(name)
            lines.append("PROP %s = %s" % (name, value))
        except Exception as exc:
            lines.append("MISS %s %s" % (name, exc))
    # string-like attributes
    for name in dir(target):
        if name.startswith("_"):
            continue
        try:
            value = getattr(target, name)
        except Exception:
            continue
        if callable(value):
            continue
        text = str(value)
        if len(text) > 800:
            text = text[:800] + "..."
        if any(key in name.lower() for key in ("display", "marker", "title", "icon", "kind", "layer", "visible", "power", "id")):
            lines.append("ATTR %s = %s" % (name, text))
open(STATUS, "w", encoding="utf-8").write("\n".join(lines))
unreal.log("POI5PROBE %s" % ("ok" if target else "missing"))
