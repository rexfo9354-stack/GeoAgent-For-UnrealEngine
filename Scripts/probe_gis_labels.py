# -*- coding: utf-8 -*-
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\gis_label_probe.txt"
subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
lines = []
for actor in subsystem.get_all_level_actors():
    label = actor.get_actor_label() or ""
    if not label.startswith("GisTask_") or not label.endswith("_name") and "_n" not in label:
        continue
    if not (label.endswith("_name") or "_n" in label.split("_")[-1]):
        continue
    comp = actor.get_component_by_class(unreal.TextRenderComponent)
    loc = actor.get_actor_location()
    rot = actor.get_actor_rotation()
    text = ""
    size = None
    hidden = None
    vis = None
    font = None
    if comp:
        try:
            text = str(comp.get_editor_property("text"))
        except Exception as exc:
            text = "text-err %s" % exc
        try:
            size = comp.get_editor_property("world_size")
        except Exception as exc:
            size = "size-err %s" % exc
        try:
            hidden = comp.hidden_in_game
        except Exception:
            hidden = "?"
        try:
            vis = comp.is_visible()
        except Exception:
            vis = "?"
        try:
            font = comp.get_editor_property("font")
            font = font.get_path_name() if font else "none"
        except Exception as exc:
            font = "font-err %s" % exc
    lines.append("%s loc %.0f %.0f %.0f yaw %.1f size %s vis %s hidden %s font %s text %s" % (
        label, loc.x, loc.y, loc.z, rot.yaw, size, vis, hidden, font, text))
    if len(lines) >= 8:
        break
open(STATUS, "w", encoding="utf-8").write("\n".join(lines) + "\ncount %d\n" % len(lines))
unreal.log("LABELPROBE %d" % len(lines))
