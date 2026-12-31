# -*- coding: utf-8 -*-
"""Inspect the loaded new_scene2 actor and where its buildings are."""
import unreal

OUT = r"D:/UrealEngie/gameBaseFatapro/Saved/new_scene2_probe.txt"
lines = []


def log(msg):
    lines.append(str(msg))
    unreal.log("SCENE2 " + str(msg))


def flush():
    open(OUT, "w", encoding="utf-8").write("\n".join(lines))


world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
log("world %s" % world.get_path_name())

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
log("loaded_actors %d" % len(actors))
scene = None
for actor in actors:
    try:
        if actor.get_class().get_name() == "DatasmithSceneActor" and actor.get_actor_label() == "new_scene2":
            scene = actor
            break
    except Exception:
        continue
if scene is None:
    log("FAIL no new_scene2")
    flush()
    raise SystemExit(0)

log("scene %s loc=%s" % (scene.get_path_name(), scene.get_actor_location()))
try:
    names = [str(item) for item in scene.get_editor_property_names()] if hasattr(scene, "get_editor_property_names") else []
except Exception as exc:
    names = ["err %s" % exc]
log("props %s" % ", ".join(names[:40]))

for prop in ("scene", "Scene", "datasmith_scene", "related_actors", "RelatedActors"):
    try:
        value = scene.get_editor_property(prop)
    except Exception as exc:
        log("prop %s ERR %s" % (prop, exc))
        continue
    text = str(value)
    if len(text) > 300:
        text = text[:300]
    log("prop %s %s" % (prop, text))
    try:
        items = list(value.values())
    except Exception:
        items = None
    if items is not None:
        log("related_count %d" % len(items))
        valid = [item for item in items if item]
        log("related_valid %d" % len(valid))
        for item in valid[:8]:
            try:
                loc = item.get_actor_location()
                log(
                    "rel %s %s %.1f,%.1f,%.1f"
                    % (item.get_class().get_name(), item.get_actor_label(), loc.x, loc.y, loc.z)
                )
            except Exception as exc:
                log("rel err %s" % exc)
        missing = len(items) - len(valid)
        log("related_missing %d" % missing)
        if items and not valid:
            log("related_raw0 %s" % items[0])

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = result[-1] if isinstance(result, tuple) else result
log("descs %s type %s" % (len(descs) if descs is not None else "none", type(result).__name__))
counts = {}
samples = []
for desc in descs or []:
    native = getattr(desc, "native_class", None)
    try:
        cls = native.get_name() if native is not None else "?"
    except Exception:
        cls = str(native)
    counts[cls] = counts.get(cls, 0) + 1
    if len(samples) < 12 and cls == "StaticMeshActor":
        samples.append("%s %s" % (desc.label, desc.actor_package))
for cls, count in sorted(counts.items(), key=lambda item: -item[1])[:15]:
    log("desc_class %s %d" % (cls, count))
for line in samples:
    log("static %s" % line)
flush()
