# -*- coding: utf-8 -*-
"""Give GIS labels a Chinese distance-field font and turn them toward the camera."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\gis_label_fix.txt"
FONT_PATH = "/Game/GIS/Font_GisLabel"


def log(msg):
    unreal.log("LABELFIX " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
labels = []
chars = set(list("0123456789-+."))
for actor in subsystem.get_all_level_actors():
    name = actor.get_actor_label() or ""
    if not name.startswith("GisTask") or actor.get_class().get_name() != "TextRenderActor":
        continue
    comp = actor.get_component_by_class(unreal.TextRenderComponent)
    if comp is None:
        continue
    text = str(comp.get_editor_property("text"))
    chars.update(list(text))
    labels.append((actor, comp, text))
log("labels %d chars %d" % (len(labels), len(chars)))

font = unreal.EditorAssetLibrary.load_asset(FONT_PATH) if unreal.EditorAssetLibrary.does_asset_exist(FONT_PATH) else None
if font is None:
    unreal.EditorAssetLibrary.make_directory("/Game/GIS")
    factory = unreal.TrueTypeFontFactory()
    options = factory.get_editor_property("import_options")
    data = options.get_editor_property("data")
    data.set_editor_property("font_name", "SimHei")
    data.set_editor_property("height", 32.0)
    data.set_editor_property("chars", "".join(sorted(chars)))
    data.set_editor_property("include_ascii_range", True)
    data.set_editor_property("use_distance_field_alpha", True)
    data.set_editor_property("distance_field_scale_factor", 4)
    data.set_editor_property("texture_page_width", 1024)
    data.set_editor_property("texture_page_max_height", 1024)
    options.set_editor_property("data", data)
    factory.set_editor_property("import_options", options)
    font = unreal.AssetToolsHelpers.get_asset_tools().create_asset("Font_GisLabel", "/Game/GIS", unreal.Font, factory)
    if font is None:
        log("font create failed")
    else:
        unreal.EditorAssetLibrary.save_asset(FONT_PATH, only_if_is_dirty=False)
        log("font created")
else:
    log("font exists")

editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
cam = editor.get_level_viewport_camera_info()
eye = cam[0] if cam else unreal.Vector(160000.0, 210000.0, 90000.0)
turned = 0
for actor, comp, text in labels:
    if font is not None:
        comp.set_editor_property("font", font)
    aim = unreal.MathLibrary.find_look_at_rotation(actor.get_actor_location(), eye)
    aim.roll = 0.0
    actor.set_actor_rotation(aim, False)
    turned += 1
try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    saved = True
except Exception as exc:
    saved = False
    log("save %s" % exc)
log("READY turned=%d font=%s saved=%s" % (turned, font is not None, saved))
