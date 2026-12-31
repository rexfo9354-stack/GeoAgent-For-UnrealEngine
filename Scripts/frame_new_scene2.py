# -*- coding: utf-8 -*-
"""Unhide new_scene2 related buildings and frame the editor camera on that cluster."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\frame_new_scene2_status.txt"
LABEL = "new_scene2"


def log(msg):
    unreal.log("FRAME_SCENE2 " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def find_scene():
    for actor in actors_sub().get_all_level_actors():
        try:
            if actor.get_class().get_name() != "DatasmithSceneActor":
                continue
            if (actor.get_actor_label() or "") == LABEL:
                return actor
        except Exception:
            continue
    return None


def related(scene):
    for prop in ("related_actors", "RelatedActors"):
        try:
            value = scene.get_editor_property(prop)
        except Exception:
            continue
        if not value:
            continue
        try:
            items = list(value.values())
        except Exception:
            items = []
        out = []
        seen = set()
        for actor in items:
            if not actor or actor == scene:
                continue
            key = id(actor)
            if key in seen:
                continue
            seen.add(key)
            out.append(actor)
        if out:
            return out
    return []


def unhide(actor):
    try:
        actor.set_is_temporarily_hidden_in_editor(False)
    except Exception:
        pass
    try:
        actor.set_actor_hidden_in_game(False)
    except Exception:
        pass


open(STATUS, "w", encoding="utf-8").write("")
log("begin")
loaded = actors_sub().get_all_level_actors()
log("loaded_actors %d" % len(loaded))
scene = find_scene()
if scene is None:
    log("FAIL no new_scene2")
    raise RuntimeError("missing new_scene2")

unhide(scene)
handle = scene.get_actor_location()
rel = related(scene)
log("handle %.1f,%.1f,%.1f related=%d" % (handle.x, handle.y, handle.z, len(rel)))

sx = sy = sz = 0.0
n = 0
minx = miny = minz = 1e30
maxx = maxy = maxz = -1e30
hidden = 0
samples = []
for actor in rel:
    unhide(actor)
    try:
        if actor.is_hidden_ed():
            hidden += 1
    except Exception:
        pass
    try:
        loc = actor.get_actor_location()
    except Exception:
        continue
    sx += loc.x
    sy += loc.y
    sz += loc.z
    n += 1
    minx = min(minx, loc.x)
    miny = min(miny, loc.y)
    minz = min(minz, loc.z)
    maxx = max(maxx, loc.x)
    maxy = max(maxy, loc.y)
    maxz = max(maxz, loc.z)
    if len(samples) < 6:
        samples.append(
            "%s %s %.1f,%.1f,%.1f"
            % (actor.get_class().get_name(), actor.get_actor_label(), loc.x, loc.y, loc.z)
        )

if n <= 0:
    log("FAIL no related locations")
    raise RuntimeError("no related")

center = unreal.Vector(sx / n, sy / n, sz / n)
log("related_center %.1f,%.1f,%.1f n=%d hidden=%d" % (center.x, center.y, center.z, n, hidden))
log("bounds min %.1f,%.1f,%.1f max %.1f,%.1f,%.1f" % (minx, miny, minz, maxx, maxy, maxz))
for sample in samples:
    log("sample %s" % sample)

dx = center.x - handle.x
dy = center.y - handle.y
dz = center.z - handle.z
dist = (dx * dx + dy * dy + dz * dz) ** 0.5
log("handle_to_center %.1f" % dist)

look_at = center
span = max(maxx - minx, maxy - miny, 80000.0)
cam_dist = min(max(span * 0.55, 120000.0), 450000.0)
cam = unreal.Vector(look_at.x, look_at.y - cam_dist, look_at.z + cam_dist * 0.65)
look = unreal.MathLibrary.find_look_at_rotation(cam, look_at)
try:
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, look)
    log("camera %.1f,%.1f,%.1f look %.1f,%.1f,%.1f" % (cam.x, cam.y, cam.z, look_at.x, look_at.y, look_at.z))
except Exception as exc:
    log("camera %s" % exc)

try:
    actors_sub().set_selected_level_actors([scene])
    log("selected new_scene2")
except Exception as exc:
    log("select %s" % exc)

log("DONE")
