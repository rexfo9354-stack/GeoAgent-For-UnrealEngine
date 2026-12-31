# -*- coding: utf-8 -*-
import unreal

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
unreal.log("HIGHRES_NOW camera %.1f,%.1f,%.1f rot p=%.1f y=%.1f" % (cam.x, cam.y, cam.z, rot.pitch, rot.yaw))
unreal.SystemLibrary.execute_console_command(world, "HighResShot 1920x1080")
unreal.log("HIGHRES_NOW shot requested")
