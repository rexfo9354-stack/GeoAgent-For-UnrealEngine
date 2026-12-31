# -*- coding: utf-8 -*-
import unreal

OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_anirtk_anim.txt"
DEST = "/Game/CesiumData/drone"


def log(msg):
    with open(OUT, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")
    unreal.log("PROBE_ANIRTK " + str(msg))


open(OUT, "w", encoding="utf-8").write("")
log("begin")

assets = unreal.EditorAssetLibrary.list_assets(DEST, recursive=True, include_folder=False)
log("asset_count %d" % len(assets))
for path in assets:
    asset = unreal.EditorAssetLibrary.load_asset(path)
    cls = asset.get_class().get_name() if asset else "None"
    log("asset %s class=%s" % (path, cls))

mesh = unreal.EditorAssetLibrary.load_asset("/Game/CesiumData/drone/anirtk.anirtk")
if mesh:
    log("anirtk_class %s" % mesh.get_class().get_name())
    try:
        log("anirtk_lods %s" % mesh.get_num_lods())
    except Exception as exc:
        log("anirtk_lods %s" % exc)
    try:
        log("anirtk_sections %s" % mesh.get_num_sections(0))
    except Exception as exc:
        log("anirtk_sections %s" % exc)
else:
    log("anirtk missing")

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
log("world %s" % (world.get_path_name() if world else "none"))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
found = 0
for actor in actors:
    try:
        label = actor.get_actor_label() or ""
        name = actor.get_name()
        cls = actor.get_class().get_name()
    except Exception:
        continue
    mesh_path = ""
    try:
        smc = actor.get_component_by_class(unreal.StaticMeshComponent)
        if smc and smc.static_mesh:
            mesh_path = smc.static_mesh.get_path_name()
    except Exception:
        mesh_path = ""
    skel_path = ""
    try:
        skc = actor.get_component_by_class(unreal.SkeletalMeshComponent)
        if skc and skc.skeletal_mesh:
            skel_path = skc.skeletal_mesh.get_path_name()
    except Exception:
        skel_path = ""
    blob = (label + " " + name + " " + mesh_path + " " + skel_path).lower()
    if "anirtk" in blob or "/cesiumdata/drone/" in blob:
        found += 1
        loc = actor.get_actor_location()
        log("actor label=%s name=%s class=%s loc=(%.2f,%.2f,%.2f) static=%s skeletal=%s" % (
            label, name, cls, loc.x, loc.y, loc.z, mesh_path, skel_path
        ))
        comps = actor.get_components_by_class(unreal.ActorComponent)
        log("  components %d" % len(comps))
        for comp in comps:
            log("  comp %s class=%s" % (comp.get_name(), comp.get_class().get_name()))

log("found_actors %d" % found)
log("DONE")
