import json, struct, os

def parse(path):
    with open(path, "rb") as f:
        f.read(12)
        json_len, json_type = struct.unpack("<I4s", f.read(8))
        js = json.loads(f.read(json_len))
        pad = (4 - (json_len % 4)) % 4
        f.read(pad)
        bin_len, bin_type = struct.unpack("<I4s", f.read(8))
        blob = f.read(bin_len)
    def acc(i):
        a = js["accessors"][i]
        bv = js["bufferViews"][a["bufferView"]]
        off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        comps = {"SCALAR":1,"VEC3":3,"VEC4":4}[a["type"]]
        out = []
        for n in range(a["count"]):
            out.append(struct.unpack_from("<"+"f"*comps, blob, off + n*comps*4))
        return out
    print("====", os.path.basename(path), "anims", len(js.get("animations", [])))
    nodes = js["nodes"]
    for anim in js.get("animations", []):
        print(" anim", anim.get("name"))
        for ch in anim["channels"]:
            node = nodes[ch["target"]["node"]]["name"]
            path = ch["target"]["path"]
            samp = anim["samplers"][ch["sampler"]]
            outs = acc(samp["output"])
            first = tuple(round(x,5) for x in outs[0])
            last = tuple(round(x,5) for x in outs[-1])
            print("  ", node, path, "first", first, "last", last, "keys", len(outs))

for p in [
    r"D:\UrealEngie\gameBaseFatapro\Saved\anirtk_test_scene_split_off.glb",
    r"D:\UrealEngie\gameBaseFatapro\Saved\anirtk_test_active_merged.glb",
    r"D:\UrealEngie\gameBaseFatapro\Saved\anirtk_test_actions_merge_action.glb",
    r"C:\Users\Admin\Desktop\anirtk.glb",
]:
    parse(p)