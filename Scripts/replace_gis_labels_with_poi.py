# -*- coding: utf-8 -*-
"""Replace GIS TextRender labels with BP_POI actors styled like the scene's BP_POI5."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\gis_poi_labels.txt"
PREFIX = "GisTask"
lines = []


def log(msg):
    lines.append(str(msg))
    unreal.log("GISPOI " + str(msg))


def apply_poi_label(template, actor, text):
    display = template.get_editor_property("display")
    display.set_editor_property("display_name", text)
    display.set_editor_property("search_keywords", text)
    display.set_editor_property("associated_model", None)
    display.set_editor_property("hide_associated_model_on_fly_to", False)
    actor.set_editor_property("display", display)

    style = template.get_editor_property("text_style")
    style.set_editor_property("show_subtitle", False)
    style.set_editor_property("subtitle", "")
    actor.set_editor_property("text_style", style)

    actor.set_editor_property("status_icons", template.get_editor_property("status_icons"))
    actor.set_editor_property("camera", template.get_editor_property("camera"))
    actor.set_editor_property("marker_kind", template.get_editor_property("marker_kind"))
    actor.set_editor_property("marker_category", "")
    actor.refresh_marker_appearance()
    shown = actor.get_editor_property("display").get_editor_property("display_name")
    return str(shown)


subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
template = None
texts = []
for actor in subsystem.get_all_level_actors():
    label = actor.get_actor_label() or ""
    if label == "BP_POI5":
        template = actor
    if label.startswith(PREFIX) and actor.get_class().get_name() == "TextRenderActor":
        texts.append(actor)

if template is None:
    log("MISSING BP_POI5")
else:
    poi_class = template.get_class()
    made = 0
    failed = 0
    for text_actor in texts:
        label = text_actor.get_actor_label() or ""
        loc = text_actor.get_actor_location()
        comp = text_actor.get_component_by_class(unreal.TextRenderComponent)
        text = str(comp.get_editor_property("text")) if comp is not None else label
        try:
            poi = subsystem.spawn_actor_from_class(poi_class, loc, unreal.Rotator(0.0, 0.0, 0.0))
            poi.set_actor_label(label)
            try:
                poi.set_folder_path("GIS任务区域")
            except Exception:
                pass
            shown = apply_poi_label(template, poi, text)
            subsystem.destroy_actor(text_actor)
            made += 1
            log("ok %s -> %s" % (label, shown))
        except Exception as exc:
            failed += 1
            log("fail %s %s" % (label, exc))
    saved = False
    try:
        unreal.EditorLoadingAndSavingUtils.save_current_level()
        saved = True
    except Exception as exc:
        log("save %s" % exc)
    log("READY made=%d failed=%d texts=%d saved=%s" % (made, failed, len(texts), saved))

open(STATUS, "w", encoding="utf-8").write("\n".join(lines) + "\n")
