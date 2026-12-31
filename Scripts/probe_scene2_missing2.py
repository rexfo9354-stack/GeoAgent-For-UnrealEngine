# -*- coding: utf-8 -*-
"""Follow-up read-only probe after related actors were resolved."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_scene2_missing2_status.txt"
HANDLE = unreal.Vector(90020.0, -88790.0, -24700.0)


def log(msg):
    unreal.log("PROBE_MISS2 " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f rot p=%.1f y=%.1f r=%.1f" % (cam.x, cam.y, cam.z, rot.pitch, rot.yaw, rot.roll))
dx = cam.x - HANDLE.x
dy = cam.y - HANDLE.y
dz = cam.z - HANDLE.z
log("camera_to_handle %.1f" % ((dx * dx + dy * dy + dz * dz) ** 0.5))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
log("loaded %d" % len(actors))
mesh_ok = 0
mesh_none = 0
hidden = 0
roots = 0
samples = 0
minx = miny = minz = 1e30
maxx = maxy = maxz = -1e30
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
    except Exception:
        continue
    if not label.startswith("Shape"):
        continue
    if label.endswith("_Root"):
        roots += 1
        continue
    try:
        if actor.is_hidden_ed() or actor.is_hidden():
            hidden += 1
    except Exception:
        pass
    loc = actor.get_actor_location()
    minx = min(minx, loc.x); maxx = max(maxx, loc.x)
    miny = min(miny, loc.y); maxy = max(maxy, loc.y)
    minz = min(minz, loc.z); maxz = max(maxz, loc.z)
    comp = actor.get_component_by_class(unreal.StaticMeshComponent)
    if comp is None or comp.static_mesh is None:
        mesh_none += 1
        continue
    mesh_ok += 1
    if samples < 5:
        log("mesh %s loc=%.1f,%.1f,%.1f mesh=%s hidden=%s" % (
            label, loc.x, loc.y, loc.z, comp.static_mesh.get_name(),
            actor.is_hidden_ed() if hasattr(actor, "is_hidden_ed") else "?"
        ))
        samples += 1

log("mesh_ok %d none %d hidden %d roots %d" % (mesh_ok, mesh_none, hidden, roots))
if mesh_ok or mesh_none:
    log("bbox x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f" % (minx, maxx, miny, maxy, minz, maxz))
log("DONE")
