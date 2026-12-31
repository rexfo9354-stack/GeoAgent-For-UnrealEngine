import unreal
OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_force_mesh_type.txt"
open(OUT, "w", encoding="utf-8").write("")
def log(msg):
    with open(OUT, "a", encoding="utf-8") as h:
        h.write(str(msg) + "\n")
enum = unreal.InterchangeForceMeshType
log("enum %s" % enum)
for name in dir(enum):
    if name.startswith("_"):
        continue
    try:
        log("%s = %s" % (name, getattr(enum, name)))
    except Exception as exc:
        log("%s err %s" % (name, exc))
pipe = unreal.InterchangeGenericAssetsPipeline()
common = pipe.get_editor_property("common_meshes_properties")
log("force default %s" % common.get_editor_property("force_all_mesh_as_type"))
mesh = pipe.get_editor_property("mesh_pipeline")
log("import_static %s import_skeletal %s combine_skeletal %s" % (
    mesh.get_editor_property("import_static_meshes"),
    mesh.get_editor_property("import_skeletal_meshes"),
    mesh.get_editor_property("combine_skeletal_meshes"),
))
anim = pipe.get_editor_property("animation_pipeline")
log("import_animations %s" % anim.get_editor_property("import_animations"))
log("DONE")