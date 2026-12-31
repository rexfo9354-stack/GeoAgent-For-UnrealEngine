#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
蜀山区 shp (WGS84) -> 3D Tiles (GLB content + tileset.json)
Pure standard library. Reads the POI86 shp suite, converts to local ENU
triangle meshes with baked vertex colors, outputs one tileset with layers:
  roads, water, green, buildings

Usage:
  python shp_to_3dtiles.py
  python shp_to_3dtiles.py --no-buildings   # skip the 62k-building layer
"""
import json, math, struct, os, sys
import shapefile

SRC = "E:/_UE5课件/地理空间数字云poi86.com/蜀山区shp"
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "output_3dtiles_shushan")

A = 6378137.0
F = 1.0 / 298.257223563
E2 = F * (2.0 - F)
HEIGHT_BASE = 35.0
LIFT = {"road": 2.5, "water": 1.0, "green": 1.8, "building": 0.0}

# road layer -> width(m), color
ROAD_LAYERS = [
    ("蜀山区_城市快速路", 14.0, (255, 87, 34)),
    ("蜀山区_城市一级道路", 10.0, (255, 152, 0)),
    ("蜀山区_城市二级道路", 7.0, (255, 193, 7)),
    ("蜀山区_城市三级道路", 5.0, (158, 158, 158)),
    ("蜀山区_国道", 9.0, (230, 81, 0)),
    ("蜀山区_省道", 7.0, (251, 140, 0)),
    ("蜀山区_县道", 5.0, (189, 189, 189)),
]
WATER_POLY = [("蜀山区_水系", (33, 150, 243))]
GREEN_COLORS = {
    "park": (76, 175, 80), "grass": (129, 199, 132), "meadow": (102, 187, 106),
    "scrub": (141, 194, 122), "farm": (200, 190, 110), "zoo": (56, 142, 60),
    "recreation_ground": (67, 160, 71), "": (124, 179, 66),
}
BUILDING_LAYER = "蜀山区_建筑_百度"
BUILDING_COLOR = (190, 190, 195)


def llh_to_ecef(lon, lat, h=0.0):
    lo, la = math.radians(lon), math.radians(lat)
    s, c = math.sin(la), math.cos(la)
    N = A / math.sqrt(1.0 - E2 * s * s)
    return ((N + h) * c * math.cos(lo), (N + h) * c * math.sin(lo), (N * (1 - E2) + h) * s)


def enu_basis(lon, lat):
    lo, la = math.radians(lon), math.radians(lat)
    slo, clo, sla, cla = math.sin(lo), math.cos(lo), math.sin(la), math.cos(la)
    return ((-slo, clo, 0.0), (-sla * clo, -sla * slo, cla), (cla * clo, cla * slo, sla))


def to_local(p, origin, east, north, up):
    dx, dy, dz = p[0] - origin[0], p[1] - origin[1], p[2] - origin[2]
    return (dx * east[0] + dy * east[1] + dz * east[2],
            dx * north[0] + dy * north[1] + dz * north[2],
            dx * up[0] + dy * up[1] + dz * up[2])


def ribbon(coords, origin, east, north, up, width, lift, color):
    pts = []
    for lon, lat in coords:
        ecef = llh_to_ecef(lon, lat, HEIGHT_BASE + lift)
        x, y, _ = to_local(ecef, origin, east, north, up)
        pts.append((x, y))
    if len(pts) < 2:
        return [], []
    verts, cols = [], []
    half = width / 2.0
    left, right = [], []
    n = len(pts)
    for i in range(n):
        if i == 0:
            dx, dy = pts[1][0] - pts[0][0], pts[1][1] - pts[0][1]
        elif i == n - 1:
            dx, dy = pts[-1][0] - pts[-2][0], pts[-1][1] - pts[-2][1]
        else:
            dx = pts[i + 1][0] - pts[i - 1][0]
            dy = pts[i + 1][1] - pts[i - 1][1]
        L = math.hypot(dx, dy) or 1.0
        nx, ny = -dy / L, dx / L
        left.append((pts[i][0] + nx * half, pts[i][1] + ny * half, lift))
        right.append((pts[i][0] - nx * half, pts[i][1] - ny * half, lift))
    for i in range(n - 1):
        for tri in ((left[i], right[i], right[i + 1]), (left[i], right[i + 1], left[i + 1])):
            for v in tri:
                verts.append(v); cols.append(color)
    return verts, cols


def point_in_tri(p, a, b, c):
    def sign(p1, p2, p3):
        return (p1[0] - p3[0]) * (p2[1] - p3[1]) - (p2[0] - p3[0]) * (p1[1] - p3[1])
    d1, d2, d3 = sign(p, a, b), sign(p, b, c), sign(p, c, a)
    if abs(d1) < 1e-9 or abs(d2) < 1e-9 or abs(d3) < 1e-9:
        return False
    return not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0))


def triangulate_ring(poly):
    poly = poly[:]
    if len(poly) > 1 and poly[0] == poly[-1]:
        poly.pop()
    if len(poly) < 3:
        return []
    area = sum(poly[i][0] * poly[(i + 1) % len(poly)][1] -
               poly[(i + 1) % len(poly)][0] * poly[i][1] for i in range(len(poly)))
    if area < 0:
        poly.reverse()
    idx = list(range(len(poly))); tris = []; guard = 0
    while len(idx) > 3 and guard < len(poly) * len(poly):
        guard += 1; found = False
        for k in range(len(idx)):
            i0, i1, i2 = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
            a, b, c = poly[i0], poly[i1], poly[i2]
            cross = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            if cross <= 1e-12:
                continue
            if any(point_in_tri(poly[j], a, b, c) for j in idx if j not in (i0, i1, i2)):
                continue
            tris.append((a, b, c)); idx.pop(k); found = True; break
        if not found:
            a = poly[idx[0]]
            for j in range(1, len(idx) - 1):
                tris.append((a, poly[idx[j]], poly[idx[j + 1]]))
            break
    if len(idx) == 3:
        tris.append((poly[idx[0]], poly[idx[1]], poly[idx[2]]))
    return tris


def poly_verts(rings, origin, east, north, up, lift, color, height_fn=None):
    verts, cols = [], []
    for ring in rings:
        xy = []
        for coord in ring:  # coords may be 2D or 3D; take lon/lat only
            lon, lat = coord[0], coord[1]
            ecef = llh_to_ecef(lon, lat, HEIGHT_BASE + lift)
            x, y, _ = to_local(ecef, origin, east, north, up)
            xy.append((x, y))
        for a, b, c in triangulate_ring(xy):
            for v in ((a[0], a[1], lift), (b[0], b[1], lift), (c[0], c[1], lift)):
                verts.append(v); cols.append(color)
    return verts, cols


def building_verts(shape, origin, east, north, up, color, height):
    """Extrude a building footprint into a simple box-ish prism (roof + walls)."""
    rings = shape.points
    # shapefile polygon: points are concatenated rings; use __geo_interface__ for rings
    gi = shape.__geo_interface__
    if gi["type"] != "Polygon":
        return [], []
    outer = gi["coordinates"][0]
    xy = []
    for lon, lat in outer:
        ecef = llh_to_ecef(lon, lat, HEIGHT_BASE)
        x, y, _ = to_local(ecef, origin, east, north, up)
        xy.append((x, y))
    if len(xy) < 3:
        return [], []
    h = float(height) if height and str(height).replace(".", "", 1).isdigit() else 10.0
    h = max(3.0, min(h, 200.0))
    verts, cols = [], []
    for a, b, c in triangulate_ring(xy):
        for v in ((a[0], a[1], h), (b[0], b[1], h), (c[0], c[1], h)):
            verts.append(v); cols.append(color)
    # walls
    for i in range(len(xy)):
        p1, p2 = xy[i], xy[(i + 1) % len(xy)]
        quad = ((p1[0], p1[1], 0), (p2[0], p2[1], 0), (p2[0], p2[1], h),
                (p1[0], p1[1], 0), (p2[0], p2[1], h), (p1[0], p1[1], h))
        for v in quad:
            verts.append(v); cols.append(tuple(max(0, c - 40) for c in color))
    return verts, cols


def write_glb(path, verts, cols, alpha=1.0):
    if not verts:
        return
    pos = b"".join(struct.pack("<3f", *v) for v in verts)
    col = b"".join(struct.pack("<4B", c[0], c[1], c[2], 255) for c in cols)
    bin_data = pos + col
    while len(bin_data) % 4:
        bin_data += b"\x00"
    count = len(verts)
    gltf = {
        "asset": {"version": "2.0", "generator": "WorkBuddy shp_to_3dtiles"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "COLOR_0": 1}, "material": 0, "mode": 4}]}],
        "materials": [{"pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, alpha], "metallicFactor": 0, "roughnessFactor": 1},
                       "doubleSided": True, "alphaMode": "BLEND" if alpha < 1 else "OPAQUE"}],
        "buffers": [{"byteLength": len(pos) + len(col)}],
        "bufferViews": [
            {"buffer": 0, "byteOffset": 0, "byteLength": len(pos), "target": 34962},
            {"buffer": 0, "byteOffset": len(pos), "byteLength": len(col), "target": 34962}],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": count, "type": "VEC3",
             "min": [min(v[0] for v in verts), min(v[1] for v in verts), min(v[2] for v in verts)],
             "max": [max(v[0] for v in verts), max(v[1] for v in verts), max(v[2] for v in verts)]},
            {"bufferView": 1, "componentType": 5121, "count": count, "type": "VEC4", "normalized": True}]
    }
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(js) % 4:
        js += b" "
    total = 12 + 8 + len(js) + 8 + len(bin_data)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, total))
        f.write(struct.pack("<I4s", len(js), b"JSON")); f.write(js)
        f.write(struct.pack("<I4s", len(bin_data), b"BIN\x00")); f.write(bin_data)


def box_from_verts(verts):
    xs = [v[0] for v in verts]; ys = [v[1] for v in verts]; zs = [v[2] for v in verts]
    return [(min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, (min(zs) + max(zs)) / 2,
            (max(xs) - min(xs)) / 2, 0, 0, 0, (max(ys) - min(ys)) / 2, 0, 0, 0, (max(zs) - min(zs)) / 2]


def transform_matrix(origin, east, north, up):
    return [east[0], east[1], east[2], 0, north[0], north[1], north[2], 0,
            up[0], up[1], up[2], 0, origin[0], origin[1], origin[2], 1]


def read_shp(name):
    return shapefile.Reader(os.path.join(SRC, name), encoding="utf-8")


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    no_buildings = "--no-buildings" in sys.argv

    # origin from road layers bbox
    allpts = []
    for name, _, _ in ROAD_LAYERS:
        r = read_shp(name)
        for s in r.shapes():
            allpts.extend(s.points)
    lons = [p[0] for p in allpts]; lats = [p[1] for p in allpts]
    lon0, lat0 = (min(lons) + max(lons)) / 2, (min(lats) + max(lats)) / 2
    origin = llh_to_ecef(lon0, lat0, 0.0)
    east, north, up = enu_basis(lon0, lat0)
    print("origin lon/lat: %.5f %.5f" % (lon0, lat0))

    layers = []

    # roads
    rv, rc = [], []
    for name, width, color in ROAD_LAYERS:
        r = read_shp(name); cnt = 0
        for s in r.shapes():
            v, c = ribbon(s.points, origin, east, north, up, width, LIFT["road"], color)
            rv.extend(v); rc.extend(c); cnt += 1
        print("  %-16s %d lines" % (name, cnt))
    write_glb(os.path.join(OUT_DIR, "roads.glb"), rv, rc)
    layers.append(("roads.glb", rv, 0.85))

    # water
    wv, wc = [], []
    for name, color in WATER_POLY:
        r = read_shp(name)
        for s in r.shapes():
            gi = s.__geo_interface__
            if gi["type"] == "Polygon":
                v, c = poly_verts(gi["coordinates"], origin, east, north, up, LIFT["water"], color)
                wv.extend(v); wc.extend(c)
    write_glb(os.path.join(OUT_DIR, "water.glb"), wv, wc, alpha=0.75)
    layers.append(("water.glb", wv, 0.75))

    # green (park/grass/meadow from 绿色区域 + 绿地)
    gv, gc = [], []
    r = read_shp("蜀山区_绿色区域")
    fn = [f[0] for f in r.fields[1:]]
    for s, rec in zip(r.shapes(), r.records()):
        fc = str(rec[fn.index("fclass")])
        color = GREEN_COLORS.get(fc, (124, 179, 66))
        gi = s.__geo_interface__
        if gi["type"] == "Polygon":
            v, c = poly_verts(gi["coordinates"], origin, east, north, up, LIFT["green"], color)
            gv.extend(v); gc.extend(c)
    r = read_shp("蜀山区_绿地")
    for s in r.shapes():
        gi = s.__geo_interface__
        if gi["type"] == "Polygon":
            v, c = poly_verts(gi["coordinates"], origin, east, north, up, LIFT["green"], (76, 175, 80))
            gv.extend(v); gc.extend(c)
    write_glb(os.path.join(OUT_DIR, "green.glb"), gv, gc, alpha=0.6)
    layers.append(("green.glb", gv, 0.6))

    # buildings (optional)
    if not no_buildings:
        bv, bc = [], []
        r = read_shp(BUILDING_LAYER)
        fn = [f[0] for f in r.fields[1:]]
        hi = fn.index("height") if "height" in fn else -1
        for s, rec in zip(r.shapes(), r.records()):
            h = rec[hi] if hi >= 0 else 10
            v, c = building_verts(s, origin, east, north, up, BUILDING_COLOR, h)
            bv.extend(v); bc.extend(c)
        write_glb(os.path.join(OUT_DIR, "buildings.glb"), bv, bc)
        layers.append(("buildings.glb", bv, 1.0))

    # tileset.json
    children = [{"boundingVolume": {"box": box_from_verts(v)}, "geometricError": 0.0,
                 "refine": "ADD", "content": {"uri": uri}} for uri, v, _ in layers]
    allverts = [v for _, v, _ in layers for v in v]
    tileset = {
        "asset": {"version": "1.1", "tilesetVersion": "1.0"},
        "geometricError": 2000.0,
        "root": {"transform": transform_matrix(origin, east, north, up),
                 "boundingVolume": {"box": box_from_verts(allverts)},
                 "geometricError": 0.0, "refine": "ADD", "children": children}
    }
    with open(os.path.join(OUT_DIR, "tileset.json"), "w", encoding="utf-8") as f:
        json.dump(tileset, f, ensure_ascii=False, indent=2)

    print("\noutput ->", OUT_DIR)
    for uri, v, _ in layers:
        print("  %-16s %7d verts  %9d bytes" % (uri, len(v), os.path.getsize(os.path.join(OUT_DIR, uri))))
    print("  tileset.json")


if __name__ == "__main__":
    main()
