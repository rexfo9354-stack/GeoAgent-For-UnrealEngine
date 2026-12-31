#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
GeoJSON (WGS84) -> 3D Tiles (GLB content + tileset.json)
Zero third-party dependencies (standard library only).

Output: output_3dtiles/
  - tileset.json   (root transform ECEF, 3 children)
  - roads.glb      (road ribbons, colored by fclass)
  - waterways.glb  (river ribbons, blue)
  - water.glb      (water polygons, blue, translucent)

Load in Cesium for Unreal 2.16.1 by adding a Cesium3DTileset whose URL points
to tileset.json (file:/// or a local HTTP server).
"""
import json, math, struct, os, sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
IN_DIR = os.path.join(SCRIPT_DIR, "output_geojson")
OUT_DIR = os.path.join(SCRIPT_DIR, "output_3dtiles")

# WGS84 ellipsoid
A = 6378137.0
F = 1.0 / 298.257223563
E2 = F * (2.0 - F)

# Base height above ellipsoid (meters) - Hefei urban area ~15-40m.
# Tune this so the vectors sit just above the terrain.
HEIGHT_BASE = 35.0
ROAD_LIFT = 2.0
WATERWAY_LIFT = 1.5
WATER_LIFT = 1.0

ROAD_WIDTH = {  # meters, by fclass
    "motorway": 12.0, "trunk": 10.0, "primary": 8.0,
    "secondary": 6.0, "tertiary": 5.0,
}
ROAD_COLOR = {
    "motorway": (255, 112, 67), "trunk": (255, 152, 0),
    "primary": (255, 193, 7), "secondary": (139, 195, 74),
    "tertiary": (144, 164, 174),
}
WATER_COLOR = (33, 150, 243)
WATERWAY_COLOR = (25, 118, 210)


# ---------- coordinate math ----------
def llh_to_ecef(lon, lat, h=0.0):
    lo, la = math.radians(lon), math.radians(lat)
    s, c = math.sin(la), math.cos(la)
    N = A / math.sqrt(1.0 - E2 * s * s)
    return ((N + h) * c * math.cos(lo),
            (N + h) * c * math.sin(lo),
            (N * (1.0 - E2) + h) * s)


def enu_basis(lon, lat):
    lo, la = math.radians(lon), math.radians(lat)
    slo, clo, sla, cla = math.sin(lo), math.cos(lo), math.sin(la), math.cos(la)
    east = (-slo, clo, 0.0)
    north = (-sla * clo, -sla * slo, cla)
    up = (cla * clo, cla * slo, sla)
    return east, north, up


def to_local(p, origin, east, north, up):
    dx, dy, dz = p[0] - origin[0], p[1] - origin[1], p[2] - origin[2]
    return (dx * east[0] + dy * east[1] + dz * east[2],
            dx * north[0] + dy * north[1] + dz * north[2],
            dx * up[0] + dy * up[1] + dz * up[2])


# ---------- geometry builders ----------
def ribbon(coords_lonlat, origin, east, north, up, width, lift, color):
    """Turn a polyline into a flat triangle strip at constant local height."""
    pts = []
    for lon, lat in coords_lonlat:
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
        z = HEIGHT_BASE + lift - HEIGHT_BASE + lift  # local z offset
        z = lift
        left.append((pts[i][0] + nx * half, pts[i][1] + ny * half, z))
        right.append((pts[i][0] - nx * half, pts[i][1] - ny * half, z))
    for i in range(n - 1):
        for tri in ((left[i], right[i], right[i + 1]),
                    (left[i], right[i + 1], left[i + 1])):
            for v in tri:
                verts.append(v)
                cols.append(color)
    return verts, cols


def point_in_tri(p, a, b, c):
    def sign(p1, p2, p3):
        return (p1[0] - p3[0]) * (p2[1] - p3[1]) - (p2[0] - p3[0]) * (p1[1] - p3[1])
    d1, d2, d3 = sign(p, a, b), sign(p, b, c), sign(p, c, a)
    if abs(d1) < 1e-9 or abs(d2) < 1e-9 or abs(d3) < 1e-9:
        return False
    return not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0))


def triangulate_ring(pts):
    """Ear-clipping triangulation of a simple 2D polygon (list of (x,y))."""
    poly = pts[:]
    if len(poly) > 1 and poly[0] == poly[-1]:
        poly.pop()
    if len(poly) < 3:
        return []
    area = sum(poly[i][0] * poly[(i + 1) % len(poly)][1] -
               poly[(i + 1) % len(poly)][0] * poly[i][1] for i in range(len(poly)))
    if area < 0:
        poly.reverse()
    idx = list(range(len(poly)))
    tris = []
    guard = 0
    while len(idx) > 3 and guard < len(poly) * len(poly):
        guard += 1
        found = False
        for k in range(len(idx)):
            i0, i1, i2 = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
            a, b, c = poly[i0], poly[i1], poly[i2]
            cross = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            if cross <= 1e-12:
                continue
            if any(point_in_tri(poly[j], a, b, c) for j in idx if j not in (i0, i1, i2)):
                continue
            tris.append((a, b, c))
            idx.pop(k)
            found = True
            break
        if not found:
            a = poly[idx[0]]
            for j in range(1, len(idx) - 1):
                tris.append((a, poly[idx[j]], poly[idx[j + 1]]))
            break
    if len(idx) == 3:
        tris.append((poly[idx[0]], poly[idx[1]], poly[idx[2]]))
    return tris


def polygon_verts(coords_lonlat, origin, east, north, up, lift, color):
    """coords_lonlat: list of rings; each ring is list of [lon,lat]."""
    verts, cols = [], []
    for ring in coords_lonlat:
        xy = []
        for lon, lat in ring:
            ecef = llh_to_ecef(lon, lat, HEIGHT_BASE + lift)
            x, y, _ = to_local(ecef, origin, east, north, up)
            xy.append((x, y))
        for a, b, c in triangulate_ring(xy):
            for v in ((a[0], a[1], lift), (b[0], b[1], lift), (c[0], c[1], lift)):
                verts.append(v)
                cols.append(color)
    return verts, cols


# ---------- GLB writer ----------
def write_glb(path, verts, cols, alpha=1.0, metallic=0.0, roughness=1.0):
    if not verts:
        return
    pos = b"".join(struct.pack("<3f", *v) for v in verts)
    col = b"".join(struct.pack("<4B", c[0], c[1], c[2], 255) for c in cols)
    bin_data = pos + col
    while len(bin_data) % 4:
        bin_data += b"\x00"
    count = len(verts)
    gltf = {
        "asset": {"version": "2.0", "generator": "WorkBuddy geojson_to_3dtiles"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [{
            "attributes": {"POSITION": 0, "COLOR_0": 1},
            "material": 0, "mode": 4
        }]}],
        "materials": [{
            "pbrMetallicRoughness": {
                "baseColorFactor": [1.0, 1.0, 1.0, alpha],
                "metallicFactor": metallic, "roughnessFactor": roughness
            },
            "doubleSided": True,
            "alphaMode": "BLEND" if alpha < 1.0 else "OPAQUE"
        }],
        "buffers": [{"byteLength": len(pos) + len(col)}],
        "bufferViews": [
            {"buffer": 0, "byteOffset": 0, "byteLength": len(pos), "target": 34962},
            {"buffer": 0, "byteOffset": len(pos), "byteLength": len(col), "target": 34962}
        ],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": count,
             "type": "VEC3", "min": [min(v[0] for v in verts), min(v[1] for v in verts), min(v[2] for v in verts)],
             "max": [max(v[0] for v in verts), max(v[1] for v in verts), max(v[2] for v in verts)]},
            {"bufferView": 1, "componentType": 5121, "count": count, "type": "VEC4", "normalized": True}
        ]
    }
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(js) % 4:
        js += b" "
    total = 12 + 8 + len(js) + 8 + len(bin_data)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, total))
        f.write(struct.pack("<I4s", len(js), b"JSON"))
        f.write(js)
        f.write(struct.pack("<I4s", len(bin_data), b"BIN\x00"))
        f.write(bin_data)


def box_from_verts(verts):
    xs = [v[0] for v in verts]; ys = [v[1] for v in verts]; zs = [v[2] for v in verts]
    cx = (min(xs) + max(xs)) / 2; cy = (min(ys) + max(ys)) / 2; cz = (min(zs) + max(zs)) / 2
    hx = (max(xs) - min(xs)) / 2; hy = (max(ys) - min(ys)) / 2; hz = (max(zs) - min(zs)) / 2
    return [cx, cy, cz, hx, 0, 0, 0, hy, 0, 0, 0, hz]


def transform_matrix(origin, east, north, up):
    return [east[0], east[1], east[2], 0,
            north[0], north[1], north[2], 0,
            up[0], up[1], up[2], 0,
            origin[0], origin[1], origin[2], 1]


# ---------- main ----------
def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    roads = json.load(open(os.path.join(IN_DIR, "hefei_roads.geojson"), encoding="utf-8"))
    ways = json.load(open(os.path.join(IN_DIR, "hefei_waterways.geojson"), encoding="utf-8"))
    water = json.load(open(os.path.join(IN_DIR, "hefei_water.geojson"), encoding="utf-8"))

    # Gather all points to compute tile origin
    allpts = []
    for fc in (roads, ways, water):
        for feat in fc["features"]:
            g = feat["geometry"]
            if g["type"] == "LineString":
                allpts.extend(g["coordinates"])
            elif g["type"] == "Polygon":
                for ring in g["coordinates"]:
                    allpts.extend(ring)
    lons = [p[0] for p in allpts]; lats = [p[1] for p in allpts]
    lon0 = (min(lons) + max(lons)) / 2.0
    lat0 = (min(lats) + max(lats)) / 2.0
    origin = llh_to_ecef(lon0, lat0, 0.0)
    east, north, up = enu_basis(lon0, lat0)
    print("origin lon/lat: %.5f %.5f" % (lon0, lat0))

    layers = []

    # roads
    rv, rc = [], []
    for feat in roads["features"]:
        fclass = feat["properties"].get("fclass", "residential")
        w = ROAD_WIDTH.get(fclass, 5.0)
        c = ROAD_COLOR.get(fclass, (144, 164, 174))
        v, col = ribbon(feat["geometry"]["coordinates"], origin, east, north, up, w, ROAD_LIFT, c)
        rv.extend(v); rc.extend(col)
    write_glb(os.path.join(OUT_DIR, "roads.glb"), rv, rc)
    layers.append(("roads.glb", rv))

    # waterways
    wv, wc = [], []
    for feat in ways["features"]:
        v, col = ribbon(feat["geometry"]["coordinates"], origin, east, north, up, 8.0, WATERWAY_LIFT, WATERWAY_COLOR)
        wv.extend(v); wc.extend(col)
    write_glb(os.path.join(OUT_DIR, "waterways.glb"), wv, wc)
    layers.append(("waterways.glb", wv))

    # water polygons
    av, ac = [], []
    for feat in water["features"]:
        v, col = polygon_verts(feat["geometry"]["coordinates"], origin, east, north, up, WATER_LIFT, WATER_COLOR)
        av.extend(v); ac.extend(col)
    write_glb(os.path.join(OUT_DIR, "water.glb"), av, ac, alpha=0.75)
    layers.append(("water.glb", av))

    # tileset.json
    children = []
    for uri, verts in layers:
        children.append({
            "boundingVolume": {"box": box_from_verts(verts)},
            "geometricError": 0.0,
            "refine": "ADD",
            "content": {"uri": uri}
        })
    allverts = [v for _, verts in layers for v in verts]
    tileset = {
        "asset": {"version": "1.1", "tilesetVersion": "1.0"},
        "geometricError": 2000.0,
        "root": {
            "transform": transform_matrix(origin, east, north, up),
            "boundingVolume": {"box": box_from_verts(allverts)},
            "geometricError": 0.0,
            "refine": "ADD",
            "children": children
        }
    }
    with open(os.path.join(OUT_DIR, "tileset.json"), "w", encoding="utf-8") as f:
        json.dump(tileset, f, ensure_ascii=False, indent=2)

    print("output ->", OUT_DIR)
    for uri, verts in layers:
        size = os.path.getsize(os.path.join(OUT_DIR, uri))
        print("  %-16s %6d verts  %8d bytes" % (uri, len(verts), size))
    print("  tileset.json")


if __name__ == "__main__":
    main()
