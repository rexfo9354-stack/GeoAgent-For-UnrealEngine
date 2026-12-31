# -*- coding: utf-8 -*-
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_scene2_view_status.txt"


def log(msg):
    unreal.log("PROBE_VIEW " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f rot p=%.1f y=%.1f r=%.1f" % (cam.x, cam.y, cam.z, rot.pitch, rot.yaw, rot.roll))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
log("loaded %d" % len(actors))
scene = None
mesh_ok = 0
mesh_none = 0
hidden = 0
samples = 0
minz = 1e30
maxz = -1e30
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
    except Exception:
        label = ""
    if actor.get_class().get_name() == "DatasmithSceneActor" and label == "new_scene2":
        scene = actor
    if not label.startswith("Shape") or label.endswith("_Root"):
        continue
    try:
        if actor.is_hidden_ed():
            hidden += 1
    except Exception:
        pass
    comp = actor.get_component_by_class(unreal.StaticMeshComponent)
    if comp is None or comp.static_mesh is None:
        mesh_none += 1
        continue
    mesh_ok += 1
    loc = actor.get_actor_location()
    minz = min(minz, loc.z)
    maxz = max(maxz, loc.z)
    if samples < 5:
        mesh_name = comp.static_mesh.get_name()
        try:
            origin, extent = actor.get_actor_bounds(False)
            log(
                "mesh %s loc=%.1f,%.1f,%.1f extent=%.1f,%.1f,%.1f mesh=%s"
                % (label, loc.x, loc.y, loc.z, extent.x, extent.y, extent.z, mesh_name)
            )
        except Exception as exc:
            log("mesh %s loc=%.1f,%.1f,%.1f mesh=%s bounds=%s" % (label, loc.x, loc.y, loc.z, mesh_name, exc))
        samples += 1

log("shape_mesh_ok %d none %d hidden %d z %.1f..%.1f" % (mesh_ok, mesh_none, hidden, minz, maxz))
if scene:
    loc = scene.get_actor_location()
    log("handle %.1f,%.1f,%.1f" % (loc.x, loc.y, loc.z))

# Put camera closer above the cluster and force a lit redraw.
look = unreal.Vector(90020.0, -88790.0, -20000.0)
cam2 = unreal.Vector(90020.0, -88790.0 - 60000.0, 40000.0)
rot2 = unreal.MathLibrary.find_look_at_rotation(cam2, look)
unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam2, rot2)
log("camera_reset %.1f,%.1f,%.1f" % (cam2.x, cam2.y, cam2.z))
try:
    unreal.SystemLibrary.execute_console_command(world, "viewmode lit")
    unreal.SystemLibrary.execute_console_command(world, "r.SkyAtmosphere 1")
except Exception as exc:
    log("viewmode %s" % exc)
log("DONE")
