# -*- coding: utf-8 -*-
"""Save the current level and every dirty map/content package."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\save_current_scene_status.txt"


def log(msg):
    unreal.log("SAVE_SCENE " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

world = None
try:
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    log("world %s" % (world.get_path_name() if world else "none"))
except Exception as exc:
    log("world %s" % exc)

level_ok = False
try:
    level_ok = bool(unreal.EditorLoadingAndSavingUtils.save_current_level())
    log("save_current_level %s" % level_ok)
except Exception as exc:
    log("save_current_level fail %s" % exc)

dirty_ok = False
try:
    dirty_ok = bool(
        unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    )
    log("save_dirty_packages %s" % dirty_ok)
except Exception as exc:
    log("save_dirty_packages fail %s" % exc)

try:
    unreal.SystemLibrary.execute_console_command(world, "SaveConfig")
    log("SaveConfig issued")
except Exception as exc:
    log("SaveConfig %s" % exc)

saved = level_ok or dirty_ok
log("DONE saved=%s level=%s dirty=%s" % (saved, level_ok, dirty_ok))
