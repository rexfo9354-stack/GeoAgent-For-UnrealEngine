# -*- coding: utf-8 -*-
"""Keep the Cesium editor view level and match the project orbit camera.

Project pawn (left pan / right yaw+pitch / middle altitude, roll always 0):
the editor viewport instead tumbles (Alt+drag) and pans along the view plane,
so the horizon rolls and the globe feels crooked. This corrects that while the
camera is above the georeference and looking down. Near the ground, left-click
selection is left to the editor.
"""
import ctypes
import math
import os
from ctypes import wintypes

import unreal

user32 = ctypes.windll.user32
VK_LBUTTON = 0x01
VK_RBUTTON = 0x02
VK_MBUTTON = 0x04
VK_SHIFT = 0x10
VK_CONTROL = 0x11
VK_MENU = 0x12

_STATE = {
    "gesture": False,
    "active": 0,
    "sx": 0,
    "sy": 0,
    "loc": None,
    "rot": None,
    "errors": 0,
}


class _POINT(ctypes.Structure):
    _fields_ = [("x", ctypes.c_long), ("y", ctypes.c_long)]


def _cursor():
    point = _POINT()
    user32.GetCursorPos(ctypes.byref(point))
    return int(point.x), int(point.y)


def _down(vk):
    return (user32.GetAsyncKeyState(vk) & 0x8000) != 0


def _editor():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def _rotator(pitch, yaw, roll):
    rot = unreal.Rotator()
    rot.pitch = float(pitch)
    rot.yaw = float(yaw)
    rot.roll = float(roll)
    return rot


def _get_camera():
    info = _editor().get_level_viewport_camera_info()
    if not isinstance(info, tuple):
        return None
    if len(info) == 3:
        ok, loc, rot = info
        if not ok:
            return None
        return loc, rot
    if len(info) == 2:
        return info[0], info[1]
    return None


def _set_camera(loc, rot):
    _editor().set_level_viewport_camera_info(loc, rot)


def _flat_axes(yaw_deg):
    yaw = math.radians(yaw_deg)
    forward = unreal.Vector(math.cos(yaw), math.sin(yaw), 0.0)
    right = unreal.Vector(-math.sin(yaw), math.cos(yaw), 0.0)
    return forward, right


def _pie_running():
    try:
        worlds = unreal.EditorLevelLibrary.get_pie_worlds()
    except Exception:
        return False
    return bool(worlds)


def _over_viewport(x, y):
    hwnd = user32.GetForegroundWindow()
    if not hwnd:
        return False
    cls_buf = ctypes.create_unicode_buffer(256)
    user32.GetClassNameW(hwnd, cls_buf, 256)
    length = user32.GetWindowTextLengthW(hwnd)
    buf = ctypes.create_unicode_buffer(length + 1)
    user32.GetWindowTextW(hwnd, buf, length + 1)
    title = buf.value
    if cls_buf.value != "UnrealWindow" and "虚幻编辑器" not in title and "Unreal Editor" not in title:
        return False
    rect = wintypes.RECT()
    if not user32.GetWindowRect(hwnd, ctypes.byref(rect)):
        return False
    width = rect.right - rect.left
    height = rect.bottom - rect.top
    if width < 400 or height < 300:
        return False
    if x < rect.left + width * 0.12 or x > rect.right - width * 0.16:
        return False
    if y < rect.top + height * 0.08 or y > rect.bottom - height * 0.05:
        return False
    return True


def _map_mode(loc, rot):
    # Above the local ground and looking down: globe viewing, not actor editing.
    return loc.z > 1500.0 and rot.pitch < -12.0


def _level_rotation(rot):
    rot.roll = 0.0
    rot.pitch = max(-80.0, min(10.0, rot.pitch))
    return rot


def _startup_level():
    if _STATE.get("leveled"):
        return
    _STATE["level_tries"] = _STATE.get("level_tries", 0) + 1
    if _STATE["level_tries"] > 3600:
        _STATE["leveled"] = True
        return
    world = _editor().get_editor_world()
    if world is None or "GameMap" not in world.get_name():
        return
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    if not any(actor.get_class().get_name() == "CesiumGeoreference" for actor in actors):
        return
    try:
        level_now()
    except Exception as exc:
        _STATE["leveled"] = True
        unreal.log_warning("cesium map camera level failed: %s" % exc)


_CMD_QUEUE = os.path.join(
    os.path.dirname(os.path.abspath(__file__)), "..", "Saved", "ue_py_queue.txt"
)


def _drain_cmd_queue():
    path = os.path.normpath(_CMD_QUEUE)
    if not os.path.isfile(path):
        return
    try:
        with open(path, "r", encoding="utf-8") as handle:
            lines = [line.strip() for line in handle.readlines() if line.strip()]
    except Exception as exc:
        unreal.log_warning("cesium map camera queue read failed: %s" % exc)
        return
    try:
        os.remove(path)
    except Exception:
        pass
    for line in lines:
        unreal.log("CESIUM_CAM_QUEUE %s" % line)
        try:
            unreal.PythonScriptLibrary.execute_python_command(line)
        except Exception:
            try:
                import runpy
                runpy.run_path(line, run_name="__main__")
            except Exception as exc:
                unreal.log_warning("cesium map camera queue failed %s: %s" % (line, exc))


def _tick(_dt):
    try:
        _drain_cmd_queue()
        _startup_level()
        _tick_inner()
        _STATE["errors"] = 0
    except Exception as exc:
        _STATE["errors"] += 1
        if _STATE["errors"] <= 3:
            unreal.log_warning("cesium map camera: %s" % exc)
        if _STATE["errors"] == 8:
            _unregister()
            unreal.log_warning("cesium map camera stopped after repeated errors")


def _tick_inner():
    if _pie_running():
        _STATE["gesture"] = False
        _STATE["active"] = 0
        return

    cam = _get_camera()
    if cam is None:
        return
    loc, rot = cam

    left = _down(VK_LBUTTON)
    right = _down(VK_RBUTTON)
    middle = _down(VK_MBUTTON)
    buttons = (1 if left else 0) | (2 if right else 0) | (4 if middle else 0)
    cx, cy = _cursor()
    modified = _down(VK_SHIFT) or _down(VK_CONTROL)

    if buttons and not _STATE["gesture"]:
        _STATE["gesture"] = True
        _STATE["active"] = 0
        if (not modified) and _over_viewport(cx, cy) and _map_mode(loc, rot):
            _STATE["active"] = buttons
            _STATE["sx"], _STATE["sy"] = cx, cy
            _STATE["loc"] = unreal.Vector(loc.x, loc.y, loc.z)
            _STATE["rot"] = _rotator(rot.pitch, rot.yaw, 0.0)

    if not buttons:
        if _STATE["active"] & 1:
            dx = cx - _STATE["sx"]
            dy = cy - _STATE["sy"]
            if abs(dx) > 6 or abs(dy) > 6:
                try:
                    unreal.get_editor_subsystem(unreal.EditorActorSubsystem).select_nothing()
                except Exception:
                    pass
        _STATE["gesture"] = False
        _STATE["active"] = 0
        if loc.z > 1500.0 and abs(rot.roll) > 0.05:
            _set_camera(loc, _level_rotation(rot))
        return

    active = _STATE["active"]
    if not active:
        if loc.z > 1500.0 and abs(rot.roll) > 0.05:
            _set_camera(loc, _level_rotation(rot))
        return

    dx = cx - _STATE["sx"]
    dy = cy - _STATE["sy"]
    base = _STATE["loc"]
    base_rot = _STATE["rot"]
    new_loc = unreal.Vector(base.x, base.y, base.z)
    new_rot = _rotator(base_rot.pitch, base_rot.yaw, 0.0)

    # Right button owns yaw/pitch (the editor look). Only the horizon is forced level.
    # Left and middle are applied from the press position so editor tumble cannot stick.
    if active & 1 and not (active & 2):
        forward, right = _flat_axes(new_rot.yaw)
        units = max(abs(base.z), 2000.0) * 0.0015
        new_loc.x = base.x + (-right.x * dx + forward.x * dy) * units
        new_loc.y = base.y + (-right.y * dx + forward.y * dy) * units
        new_loc.z = base.z
        _set_camera(new_loc, new_rot)
        return

    if active & 4 and not (active & 2):
        units = max(abs(base.z), 2000.0) * 0.003
        new_loc.z = max(300.0, base.z - dy * units)
        _set_camera(new_loc, new_rot)
        return

    if abs(rot.roll) > 0.05:
        rot.roll = 0.0
        _set_camera(loc, rot)


def _register(callback):
    register = getattr(unreal, "register_slate_post_tick_callback", None)
    if register is None:
        import _unreal_slate
        register = _unreal_slate.register_slate_post_tick_callback
    return register(callback)


def _unregister():
    handle = getattr(unreal, "_cesium_map_cam_handle", None)
    if not handle:
        return
    unregister = getattr(unreal, "unregister_slate_post_tick_callback", None)
    if unregister is None:
        import _unreal_slate
        unregister = _unreal_slate.unregister_slate_post_tick_callback
    try:
        unregister(handle)
    except Exception:
        pass
    unreal._cesium_map_cam_handle = None


def install():
    _unregister()
    unreal._cesium_map_cam_handle = _register(_tick)
    unreal.log("CESIUM_CAM_OK left pan, right yaw/pitch, middle altitude, roll locked")


def level_now():
    world = _editor().get_editor_world()
    georef = unreal.CesiumGeoreference.get_default_georeference(world)
    origin = georef.get_origin_longitude_latitude_height()
    unreal.log(
        "CESIUM_CAM_BEGIN origin lon %.5f lat %.5f h %.1f"
        % (origin.x, origin.y, origin.z)
    )

    changed = False
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    for actor in actors:
        cls = actor.get_class().get_name()
        if "Cesium" not in cls and cls != "PlayerStart":
            continue
        loc = actor.get_actor_location()
        rot = actor.get_actor_rotation()
        unreal.log(
            "CESIUM_CAM_ACTOR %s %s loc %.1f %.1f %.1f rot p %.2f y %.2f r %.2f"
            % (cls, actor.get_actor_label(), loc.x, loc.y, loc.z, rot.pitch, rot.yaw, rot.roll)
        )
        if cls in ("CesiumGeoreference", "Cesium3DTileset") and (
            abs(rot.pitch) > 0.05 or abs(rot.yaw) > 0.05 or abs(rot.roll) > 0.05
        ):
            actor.set_actor_rotation(_rotator(0.0, 0.0, 0.0), False)
            changed = True
            unreal.log("CESIUM_CAM_ACTOR reset %s" % actor.get_actor_label())
        elif cls == "PlayerStart" and (abs(rot.roll) > 0.05 or rot.pitch < -80.0 or rot.pitch > 10.0):
            pitch = rot.pitch if -80.0 <= rot.pitch <= 10.0 else -37.0
            actor.set_actor_rotation(_rotator(pitch, rot.yaw, 0.0), False)
            changed = True

    cam = _get_camera()
    if cam is None:
        unreal.log_warning("CESIUM_CAM_BEGIN no viewport camera")
        return

    loc, rot = cam
    unreal.log(
        "CESIUM_CAM_BEFORE loc %.1f %.1f %.1f p %.2f y %.2f r %.2f"
        % (loc.x, loc.y, loc.z, rot.pitch, rot.yaw, rot.roll)
    )
    crooked = abs(rot.roll) > 2.0 or rot.pitch < -85.0 or rot.pitch > 20.0
    if crooked or (abs(loc.x) + abs(loc.y) + abs(loc.z) < 1.0):
        loc = unreal.Vector(0.0, 60000.0, 45000.0)
        rot = _rotator(-37.0, -90.0, 0.0)
        unreal.log("CESIUM_CAM_REBUILT south overlook")
    else:
        rot = _level_rotation(rot)
    _set_camera(loc, rot)
    _STATE["leveled"] = True
    unreal.log("CESIUM_CAM_AFTER p %.2f y %.2f r %.2f" % (rot.pitch, rot.yaw, rot.roll))

    if changed:
        try:
            unreal.EditorLoadingAndSavingUtils.save_current_level()
        except Exception as exc:
            unreal.log_warning("CESIUM_CAM save failed: %s" % exc)


if not globals().get("INSTALL_ONLY"):
    level_now()
    install()
