# -*- coding: utf-8 -*-
"""Check whether Shape meshes are attached to their Root actors."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_building_attach.txt"


def log(msg):
    unreal.log("ATTACH " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
roots = {}
meshes = []
for actor in actors:
    label = actor.get_actor_label() or ""
    if label.startswith("Shape") and label.endswith("_Root"):
        roots[label] = actor
    elif label.startswith("Shape") and actor.get_class().get_name() == "StaticMeshActor":
        meshes.append(actor)

attached = 0
detached = 0
samples = 0
for mesh in meshes:
    label = mesh.get_actor_label() or ""
    parent = None
    try:
        parent = mesh.get_attach_parent_actor()
    except Exception as exc:
        parent = "err %s" % exc
    root = roots.get(label + "_Root")
    parent_label = ""
    try:
        parent_label = parent.get_actor_label() if parent and not isinstance(parent, str) else str(parent)
    except Exception:
        parent_label = str(parent)
    if root and parent == root:
        attached += 1
    else:
        detached += 1
    if samples < 8 or label in ("Shape_10000", "Shape_11552", "Shape_11546"):
        mesh_loc = mesh.get_actor_location()
        root_loc = root.get_actor_location() if root else None
        log("sample %s parent=%s meshz %.1f rootz %s" % (
            label, parent_label, mesh_loc.z, ("%.1f" % root_loc.z) if root_loc else "none"
        ))
        samples += 1

log("attached %d detached %d roots %d meshes %d" % (attached, detached, len(roots), len(meshes)))
log("DONE")
