# -*- coding: utf-8 -*-
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_scene2_camera_ground_status.txt"


def log(msg):
    unreal.log("PROBE_CAM " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f rot p=%.1f y=%.1f r=%.1f" % (cam.x, cam.y, cam.z, rot.pitch, rot.yaw, rot.roll))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
nearest = None
nearest_d = 1e30
visible_mesh = 0
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
    except Exception:
        continue
    cls = actor.get_class().get_name()
    if "Ultra_Dynamic_Sky" in cls:
        try:
            log("uds_time %s" % actor.get_editor_property("time_of_day"))
        except Exception:
            try:
                log("uds_time %s" % actor.get_editor_property("Time of Day"))
            except Exception as exc:
                log("uds_time %s" % exc)
    if not label.startswith("Shape") or label.endswith("_Root"):
        continue
    loc = actor.get_actor_location()
    dx = loc.x - cam.x
    dy = loc.y - cam.y
    dz = loc.z - cam.z
    d = (dx * dx + dy * dy + dz * dz) ** 0.5
    if d < nearest_d:
        nearest_d = d
        nearest = (label, loc)
    try:
        if not actor.is_hidden_ed():
            visible_mesh += 1
    except Exception:
        visible_mesh += 1

log("visible_mesh %d" % visible_mesh)
if nearest:
    log("nearest %s %.1f,%.1f,%.1f dist %.1f" % (nearest[0], nearest[1].x, nearest[1].y, nearest[1].z, nearest_d))

start = unreal.Vector(cam.x, cam.y, cam.z + 200000.0)
end = unreal.Vector(cam.x, cam.y, cam.z - 200000.0)
try:
    hit = unreal.SystemLibrary.line_trace_single(
        world,
        start,
        end,
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
        True,
        [],
        unreal.DrawDebugTrace.NONE,
        True,
    )
    log("trace_hit %s" % hit)
    if hit:
        try:
            log("trace_loc %.1f,%.1f,%.1f actor=%s" % (
                hit.location.x, hit.location.y, hit.location.z,
                hit.get_actor().get_actor_label() if hit.get_actor() else "none",
            ))
        except Exception as exc:
            log("trace_detail %s" % exc)
except Exception as exc:
    log("trace_err %s" % exc)

log("DONE")
