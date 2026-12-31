# -*- coding: utf-8 -*-
"""Lower rectangular GIS area transparency by 30 percent. Routes and points stay."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\gis_rect_opacity_status.txt"
library = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log("RECTFADE " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def denser(opacity):
    return 1.0 - (1.0 - float(opacity)) * 0.7


open(STATUS, "w", encoding="utf-8").write("")
changed = 0
for path in unreal.EditorAssetLibrary.list_assets("/Game/GIS", recursive=True):
    if "MI_GisGlass_" not in path:
        continue
    inst = unreal.EditorAssetLibrary.load_asset(path.split(".")[0])
    if inst is None:
        continue
    old = library.get_material_instance_scalar_parameter_value(inst, "Opacity")
    if abs(old - 0.26) > 0.03 and abs(old - 0.34) > 0.03:
        log("keep %s %.3f" % (path, old))
        continue
    new = denser(old)
    library.set_material_instance_scalar_parameter_value(inst, "Opacity", new)
    unreal.EditorAssetLibrary.save_asset(path.split(".")[0], only_if_is_dirty=False)
    log("opacity %s %.3f -> %.3f" % (path, old, new))
    changed += 1
log("READY changed=%d" % changed)
