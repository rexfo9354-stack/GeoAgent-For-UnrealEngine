import json
import struct

path = r"C:\Users\Admin\Desktop\anirtk.glb"
out = r"D:\UrealEngie\gameBaseFatapro\Saved\inspect_anirtk_glb_pos.txt"

def log(msg):
    with open(out, "a", encoding="utf-8") as h:
        h.write(str(msg) + "\n")
    print(msg)

open(out, "w", encoding="utf-8").write("")

with open(path, "rb") as f:
    magic, version, length = struct.unpack("<4sII", f.read(12))
    log("magic=%s version=%d length=%d" % (magic, version, length))
    json_len, json_type = struct.unpack("<I4s", f.read(8))
    js = json.loads(f.read(json_len))
    pad = (4 - (json_len % 4)) % 4
    f.read(pad)
    bin_len, bin_type = struct.unpack("<I4s", f.read(8))
    blob = f.read(bin_len)

def accessor_values(acc_index):
    acc = js["accessors"][acc_index]
    bv = js["bufferViews"][acc["bufferView"]]
    offset = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    n = acc["count"]
    ctype = acc["componentType"]
    typ = acc["type"]
    comps = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[typ]
    fmt = {5120: "b", 5121: "B", 5122: "h", 5123: "H", 5125: "I", 5126: "f"}[ctype]
    size = struct.calcsize("<" + fmt)
    stride = bv.get("byteStride", size * comps)
    vals = []
    for i in range(n):
        base = offset + i * stride
        item = struct.unpack_from("<" + fmt * comps, blob, base)
        vals.append(item)
    return vals

nodes = js.get("nodes", [])
log("nodes %d meshes %d animations %d skins %d" % (
    len(nodes), len(js.get("meshes", [])), len(js.get("animations", [])), len(js.get("skins", [])),
))
for i, node in enumerate(nodes):
    name = node.get("name", "?")
    t = node.get("translation")
    r = node.get("rotation")
    s = node.get("scale")
    children = node.get("children")
    mesh = node.get("mesh")
    log("node %d name=%s mesh=%s children=%s T=%s R=%s S=%s" % (i, name, mesh, children, t, r, s))

for ai, anim in enumerate(js.get("animations", [])):
    log("ANIM %d name=%s channels=%d samplers=%d" % (
        ai, anim.get("name"), len(anim.get("channels", [])), len(anim.get("samplers", [])),
    ))
    for ci, ch in enumerate(anim.get("channels", [])):
        target = ch.get("target", {})
        node_i = target.get("node")
        node_name = nodes[node_i].get("name") if node_i is not None and node_i < len(nodes) else "?"
        path = target.get("path")
        samp = anim["samplers"][ch["sampler"]]
        ins = accessor_values(samp["input"])
        outs = accessor_values(samp["output"])
        first = outs[0] if outs else None
        last = outs[-1] if outs else None
        uniq = []
        for v in outs:
            key = tuple(round(x, 6) for x in v)
            if key not in uniq:
                uniq.append(key)
            if len(uniq) > 8:
                break
        log("  ch %d node=%s(%s) path=%s keys=%d t0=%.4f t1=%.4f first=%s last=%s unique_preview=%s" % (
            ci, node_i, node_name, path, len(outs), ins[0][0] if ins else -1, ins[-1][0] if ins else -1,
            first, last, uniq[:8],
        ))

log("DONE")