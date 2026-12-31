# -*- coding: utf-8 -*-
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_scene2_after_save_status.txt"


def log(msg):
    unreal.log("PROBE_AFTER " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
log("loaded %d" % len(actors))
scene = None
for actor in actors:
    try:
        if actor.get_class().get_name() == "DatasmithSceneActor" and (actor.get_actor_label() or "") == "new_scene2":
            scene = actor
            break
    except Exception:
        continue
if scene is None:
    log("FAIL no new_scene2 loaded")
    raise SystemExit(0)

handle = scene.get_actor_location()
log("handle %.1f,%.1f,%.1f" % (handle.x, handle.y, handle.z))
rel = []
try:
    value = scene.get_editor_property("related_actors")
    rel = [a for a in value.values() if a and a != scene]
except Exception as exc:
    log("related %s" % exc)
log("related %d" % len(rel))
sx = sy = sz = 0.0
n = 0
for actor in rel[:]:
    try:
        loc = actor.get_actor_location()
    except Exception:
        continue
    sx += loc.x
    sy += loc.y
    sz += loc.z
    n += 1
if n:
    log("related_center %.1f,%.1f,%.1f n=%d" % (sx / n, sy / n, sz / n, n))
    sample = rel[0]
    loc = sample.get_actor_location()
    log("sample %s %.1f,%.1f,%.1f" % (sample.get_actor_label(), loc.x, loc.y, loc.z))
    try:
        rel_loc = sample.get_editor_property("root_component").get_editor_property("relative_location")
        log("sample_relative %.1f,%.1f,%.1f" % (rel_loc.x, rel_loc.y, rel_loc.z))
    except Exception as exc:
        log("sample_relative %s" % exc)

# package dirty?
dirty = 0
for actor in rel[:20]:
    try:
        if actor.get_outermost().is_dirty():
            dirty += 1
    except Exception:
        try:
            if actor.get_package().is_dirty():
                dirty += 1
        except Exception:
            pass
log("dirty_sample20 %d" % dirty)
log("DONE")
