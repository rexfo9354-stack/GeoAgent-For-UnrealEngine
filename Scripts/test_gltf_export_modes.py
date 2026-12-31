import bpy
import json
import struct
import os

OUT_DIR = r"D:\UrealEngie\gameBaseFatapro\Saved"
LOG = os.path.join(OUT_DIR, "test_gltf_export_modes.txt")
open(LOG, "w", encoding="utf-8").write("")

def log(msg):
    with open(LOG, "a", encoding="utf-8") as h:
        h.write(str(msg) + "\n")
    print(msg)

def parse_glb(path):
    with open(path, "rb") as f:
        magic, version, length = struct.unpack("<4sII", f.read(12))
        json_len, json_type = struct.unpack("<I4s", f.read(8))
        js = json.loads(f.read(json_len))
    anims = js.get("animations", [])
    nodes = js.get("nodes", [])
    log("FILE %s anims=%d" % (os.path.basename(path), len(anims)))
    for i, anim in enumerate(anims):
        chans = []
        for ch in anim.get("channels", []):
            node_i = ch.get("target", {}).get("node")
            name = nodes[node_i].get("name") if node_i is not None else "?"
            chans.append("%s:%s" % (name, ch.get("target", {}).get("path")))
        log("  ANIM %d name=%s channels=%s" % (i, anim.get("name"), chans))
    for i, node in enumerate(nodes):
        if str(node.get("name", "")).startswith("polySurface4387."):
            log("  NODE %s T=%s S=%s" % (node.get("name"), node.get("translation"), node.get("scale")))

bpy.ops.wm.open_mainfile(filepath=r"C:\Users\Admin\Desktop\anirtk.blend")

cases = [
    ("scene_split_on", dict(export_animation_mode="SCENE", export_anim_scene_split_object=True)),
    ("scene_split_off", dict(export_animation_mode="SCENE", export_anim_scene_split_object=False)),
    ("active_merged", dict(export_animation_mode="ACTIVE_ACTIONS")),
    ("actions_merge_action", dict(export_animation_mode="ACTIONS", export_merge_animation="ACTION")),
    ("actions_no_merge", dict(export_animation_mode="ACTIONS", export_merge_animation="NONE")),
]

for name, extra in cases:
    path = os.path.join(OUT_DIR, "anirtk_test_%s.glb" % name)
    kwargs = dict(
        filepath=path,
        export_format="GLB",
        export_animations=True,
        export_draco_mesh_compression_enable=False,
    )
    kwargs.update(extra)
    log("EXPORT %s %s" % (name, extra))
    try:
        bpy.ops.export_scene.gltf(**kwargs)
        parse_glb(path)
    except Exception as e:
        log("FAIL %s %s" % (name, e))

log("DONE")