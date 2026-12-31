# -*- coding: utf-8 -*-
"""Parse Kaydara FBX binary nodes and print mesh sizes."""
import struct
from pathlib import Path

FBX = Path(r"C:\Users\Admin\Desktop\anirtk\anirtk.fbx")
OUT = Path(r"D:\UrealEngie\gameBaseFatapro\Saved\inspect_anirtk_fbx.txt")


def read_prop(data, off):
    t = chr(data[off])
    off += 1
    if t == "Y":
        return struct.unpack_from("<h", data, off)[0], off + 2
    if t == "C":
        return data[off], off + 1
    if t == "I":
        return struct.unpack_from("<i", data, off)[0], off + 4
    if t == "F":
        return struct.unpack_from("<f", data, off)[0], off + 4
    if t == "D":
        return struct.unpack_from("<d", data, off)[0], off + 8
    if t == "L":
        return struct.unpack_from("<q", data, off)[0], off + 8
    if t in ("S", "R"):
        n = struct.unpack_from("<I", data, off)[0]
        off += 4
        raw = data[off:off + n]
        off += n
        if t == "S":
            try:
                return raw.decode("utf-8", "replace"), off
            except Exception:
                return raw, off
        return raw, off
    if t in ("f", "d", "l", "i", "b"):
        length, encoding, packed = struct.unpack_from("<III", data, off)
        off += 12
        payload = data[off:off + packed]
        off += packed
        if encoding == 1:
            import zlib
            payload = zlib.decompress(payload)
        fmt = {"f": "f", "d": "d", "l": "q", "i": "i", "b": "b"}[t]
        count = length
        return ("ARRAY", t, count, payload), off
    raise RuntimeError("unknown prop %r at %d" % (t, off - 1))


def parse_node(data, off, version, acc, depth=0):
    if version >= 7500:
        end, nprop, plen = struct.unpack_from("<QQQ", data, off)
        off += 24
        nlen = data[off]
        off += 1
        null_len = 25
    else:
        end, nprop, plen = struct.unpack_from("<III", data, off)
        off += 12
        nlen = data[off]
        off += 1
        null_len = 13
    if end == 0:
        return None, off
    name = data[off:off + nlen].decode("ascii", "replace")
    off += nlen
    props = []
    for _ in range(nprop):
        val, off = read_prop(data, off)
        props.append(val)
    children = []
    while off < end:
        child, off = parse_node(data, off, version, acc, depth + 1)
        if child is None:
            break
        children.append(child)
    node = {"name": name, "props": props, "children": children}
    if name == "Geometry":
        acc["geometries"].append(node)
    return node, end


def child_array(node, name):
    for ch in node["children"]:
        if ch["name"] == name and ch["props"]:
            p = ch["props"][0]
            if isinstance(p, tuple) and p and p[0] == "ARRAY":
                return p
    return None


def geom_name(node):
    if len(node["props"]) >= 2 and isinstance(node["props"][1], str):
        return node["props"][1]
    if node["props"] and isinstance(node["props"][0], str):
        return node["props"][0]
    return "?"


def main():
    data = FBX.read_bytes()
    version = struct.unpack_from("<I", data, 23)[0]
    lines = ["size %d version %d" % (len(data), version)]
    acc = {"geometries": []}
    off = 27
    while off < len(data):
        node, off = parse_node(data, off, version, acc)
        if node is None:
            break
    lines.append("geometries %d" % len(acc["geometries"]))
    total_v = 0
    total_p = 0
    for g in acc["geometries"]:
        verts = child_array(g, "Vertices")
        idx = child_array(g, "PolygonVertexIndex")
        nrm = None
        uv = None
        for ch in g["children"]:
            if ch["name"] == "LayerElementNormal":
                nrm = child_array(ch, "Normals")
            if ch["name"] == "LayerElementUV":
                uv = child_array(ch, "UV")
        vcount = (verts[2] // 3) if verts else 0
        icount = idx[2] if idx else 0
        # polygon count: negative indices mark polygon ends
        pcount = 0
        if idx:
            raw = idx[3]
            fmt = "<i" if idx[1] == "i" else "<q"
            step = 4 if idx[1] == "i" else 8
            for i in range(idx[2]):
                val = struct.unpack_from(fmt, raw, i * step)[0]
                if val < 0:
                    pcount += 1
        ncount = (nrm[2] // 3) if nrm else 0
        uvcount = (uv[2] // 2) if uv else 0
        total_v += vcount
        total_p += pcount
        lines.append(
            "geom %s verts %d polyidx %d polys %d normals %d uvs %d"
            % (geom_name(g), vcount, icount, pcount, ncount, uvcount)
        )
    lines.append("total_verts %d total_polys %d" % (total_v, total_p))
    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
