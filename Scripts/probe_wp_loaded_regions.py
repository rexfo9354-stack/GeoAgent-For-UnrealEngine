# -*- coding: utf-8 -*-
"""Check World Partition streaming flags and which remaining buildings sit in loaded editor regions."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_wp_loaded_regions.txt"
ORIGIN_REGION = (
    -102480.867188,
    -102536.195312,
    102491.187500,
    102276.851562,
)


def log(msg):
    unreal.log("WP_REGION " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def center_of(desc):
    bounds = desc.bounds
    mn = bounds.min
    mx = bounds.max
    return (
        (mn.x + mx.x) * 0.5,
        (mn.y + mx.y) * 0.5,
        (mn.z + mx.z) * 0.5,
    )


def inside_origin_region(x, y):
    return (
        ORIGIN_REGION[0] <= x <= ORIGIN_REGION[2]
        and ORIGIN_REGION[1] <= y <= ORIGIN_REGION[3]
    )


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
cam, rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
log("camera %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z))
log("camera_in_saved_origin_region %s" % inside_origin_region(cam.x, cam.y))

ws = world.get_world_settings()
wp = ws.get_editor_property("world_partition")
log("world_partition %s" % wp)
for prop in ("b_enable_streaming", "enable_streaming", "bEnableStreaming"):
    try:
        log("wp %s=%s" % (prop, wp.get_editor_property(prop)))
    except Exception as exc:
        log("wp %s ERR %s" % (prop, exc))

for name in (
    "is_streaming_enabled",
    "is_streaming_enabled_in_editor",
    "is_streaming_in_enabled",
    "supports_streaming",
    "get_user_loaded_editor_regions",
    "can_stream",
):
    fn = getattr(wp, name, None)
    if callable(fn):
        try:
            log("wp.%s %s" % (name, fn()))
        except Exception as exc:
            log("wp.%s ERR %s" % (name, exc))
    else:
        log("wp.%s missing" % name)

# Python dir of streaming-related members
members = [name for name in dir(wp) if "stream" in name.lower() or "region" in name.lower() or "load" in name.lower()]
log("wp_members " + ",".join(members[:80]))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
loaded_shape = []
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
        cls = actor.get_class().get_name()
        loc = actor.get_actor_location()
    except Exception:
        continue
    if label.startswith("Shape"):
        loaded_shape.append((label, cls, loc.x, loc.y, loc.z))
log("loaded_shape_actors %d" % len(loaded_shape))
for row in loaded_shape[:12]:
    log("loaded_shape %s %s %.1f,%.1f,%.1f in_saved_region %s" % (
        row[0], row[1], row[2], row[3], row[4], inside_origin_region(row[2], row[3])
    ))

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
inside = 0
outside = 0
inside_low = 0
outside_low = 0
near_cam_inside = 0
near_cam_outside = 0
for desc in descs:
    label = str(desc.label or "")
    cls = desc.native_class.get_name() if desc.native_class else ""
    if not (label.startswith("Shape") and cls == "StaticMeshActor" and not label.endswith("_Root")):
        continue
    x, y, z = center_of(desc)
    in_region = inside_origin_region(x, y)
    if in_region:
        inside += 1
        if z <= -10000:
            inside_low += 1
    else:
        outside += 1
        if z <= -10000:
            outside_low += 1
    dx = x - cam.x
    dy = y - cam.y
    dz = z - cam.z
    if (dx * dx + dy * dy + dz * dz) ** 0.5 <= 51200:
        if in_region:
            near_cam_inside += 1
        else:
            near_cam_outside += 1

log("remaining_mesh_in_saved_region %d outside %d" % (inside, outside))
log("remaining_low_in_saved_region %d outside %d" % (inside_low, outside_low))
log("near_512m_in_saved_region %d outside %d" % (near_cam_inside, near_cam_outside))
log("DONE")
