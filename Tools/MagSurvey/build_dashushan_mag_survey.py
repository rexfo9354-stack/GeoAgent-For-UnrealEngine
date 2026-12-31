#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
大蜀山地区地磁采集作业区生成器

输入边界（WGS84，用户给定四角）：
  117.18,31.86  117.18,31.85  117.20,31.85  117.20,31.86

输出：
  Data/MagSurvey_Dashushan/*.geojson + mission_area.json
  Content/CesiumData/mag_survey_dashushan/{tileset.json, *.glb}

图层：项目区 / 起降点 / 管廊 / 管制区 / 高度层 / 作业航线 / 安全边界 / 标注
零第三方依赖（标准库）。
"""
from __future__ import annotations

import json
import math
import os
import struct
from typing import Dict, Iterable, List, Sequence, Tuple

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DATA_DIR = os.path.join(ROOT, "Data", "MagSurvey_Dashushan")
OUT_DIR = os.path.join(ROOT, "Content", "CesiumData", "mag_survey_dashushan")

# ---------- 用户给定项目区四角（lon, lat）闭合环 ----------
PROJECT_RING = [
    [117.18, 31.86],
    [117.18, 31.85],
    [117.20, 31.85],
    [117.20, 31.86],
    [117.18, 31.86],
]

LON_MIN, LON_MAX = 117.18, 117.20
LAT_MIN, LAT_MAX = 31.85, 31.86
CENTER_LON = (LON_MIN + LON_MAX) / 2.0
CENTER_LAT = (LAT_MIN + LAT_MAX) / 2.0

# 大蜀山附近平原椭球高（米），矢量抬升基于此
HEIGHT_BASE = 45.0

# WGS84
A = 6378137.0
F = 1.0 / 298.257223563
E2 = F * (2.0 - F)

Vec3 = Tuple[float, float, float]
Color = Tuple[int, int, int]


# ---------- 坐标 ----------
def meters_per_deg(lat: float) -> Tuple[float, float]:
    m_lat = 111132.92 - 559.82 * math.cos(2 * math.radians(lat))
    m_lon = 111412.84 * math.cos(math.radians(lat)) - 93.5 * math.cos(3 * math.radians(lat))
    return m_lon, m_lat


M_LON, M_LAT = meters_per_deg(CENTER_LAT)


def offset_ll(lon: float, lat: float, east_m: float, north_m: float) -> List[float]:
    return [lon + east_m / M_LON, lat + north_m / M_LAT]


def buffer_ring(ring: Sequence[Sequence[float]], buffer_m: float) -> List[List[float]]:
    """轴对齐矩形外扩/内缩（米）。buffer_m>0 外扩。"""
    lons = [p[0] for p in ring[:-1]]
    lats = [p[1] for p in ring[:-1]]
    dlon = buffer_m / M_LON
    dlat = buffer_m / M_LAT
    lo0, lo1 = min(lons) - dlon, max(lons) + dlon
    la0, la1 = min(lats) - dlat, max(lats) + dlat
    return [[lo0, la1], [lo0, la0], [lo1, la0], [lo1, la1], [lo0, la1]]


def circle_ring(lon: float, lat: float, radius_m: float, n: int = 32) -> List[List[float]]:
    pts = []
    for i in range(n):
        ang = 2.0 * math.pi * i / n
        pts.append(offset_ll(lon, lat, radius_m * math.cos(ang), radius_m * math.sin(ang)))
    pts.append(pts[0][:])
    return pts


def rect_ring(lon0: float, lat0: float, lon1: float, lat1: float) -> List[List[float]]:
    return [
        [lon0, lat1],
        [lon0, lat0],
        [lon1, lat0],
        [lon1, lat1],
        [lon0, lat1],
    ]


def feature(geom_type: str, coords, props: dict) -> dict:
    return {
        "type": "Feature",
        "properties": props,
        "geometry": {"type": geom_type, "coordinates": coords},
    }


def fc(features: List[dict], name: str) -> dict:
    return {
        "type": "FeatureCollection",
        "name": name,
        "crs": {"type": "name", "properties": {"name": "urn:ogc:def:crs:OGC:1.3:CRS84"}},
        "features": features,
    }


# ---------- 图层构造 ----------
def build_layers() -> Dict[str, dict]:
    # 1) 项目区
    project = [
        feature(
            "Polygon",
            [PROJECT_RING],
            {
                "layer": "项目区",
                "name": "大蜀山地磁采集项目区",
                "id": "DSS-MAG-PROJECT",
                "area_km2": round((LON_MAX - LON_MIN) * M_LON * (LAT_MAX - LAT_MIN) * M_LAT / 1e6, 3),
            },
        )
    ]

    # 2) 安全边界：外扩 80m 的边界框环（用线）
    safety_outer = buffer_ring(PROJECT_RING, 80.0)
    safety = [
        feature(
            "Polygon",
            [safety_outer, list(reversed(PROJECT_RING))],
            {
                "layer": "安全边界",
                "name": "作业安全边界(外扩80m)",
                "id": "DSS-MAG-SAFETY",
                "buffer_m": 80,
            },
        ),
        feature(
            "LineString",
            safety_outer,
            {
                "layer": "安全边界",
                "name": "安全边界线",
                "id": "DSS-MAG-SAFETY-LINE",
                "buffer_m": 80,
            },
        ),
    ]

    # 3) 起降点：西南主起降 + 东北备降
    lz_main = (117.1825, 31.8520)
    lz_alt = (117.1975, 31.8580)
    takeoff = [
        feature(
            "Polygon",
            [circle_ring(lz_main[0], lz_main[1], 35.0)],
            {
                "layer": "起降点",
                "name": "主起降点 LZ-A",
                "id": "DSS-MAG-LZ-A",
                "role": "primary",
                "pad_radius_m": 35,
            },
        ),
        feature(
            "Polygon",
            [circle_ring(lz_alt[0], lz_alt[1], 30.0)],
            {
                "layer": "起降点",
                "name": "备降点 LZ-B",
                "id": "DSS-MAG-LZ-B",
                "role": "alternate",
                "pad_radius_m": 30,
            },
        ),
        feature(
            "Point",
            [lz_main[0], lz_main[1]],
            {"layer": "起降点", "name": "主起降点", "id": "DSS-MAG-LZ-A-PT"},
        ),
        feature(
            "Point",
            [lz_alt[0], lz_alt[1]],
            {"layer": "起降点", "name": "备降点", "id": "DSS-MAG-LZ-B-PT"},
        ),
    ]

    # 4) 管廊：东西向综合管廊穿越项目区中部（宽 40m）
    corridor_lat = CENTER_LAT
    half_w = 20.0 / M_LAT
    corridor_poly = rect_ring(LON_MIN + 0.001, corridor_lat - half_w, LON_MAX - 0.001, corridor_lat + half_w)
    corridor_line = [
        [LON_MIN + 0.0005, corridor_lat],
        [CENTER_LON, corridor_lat],
        [LON_MAX - 0.0005, corridor_lat],
    ]
    corridor = [
        feature(
            "Polygon",
            [corridor_poly],
            {
                "layer": "管廊",
                "name": "综合管廊廊道",
                "id": "DSS-MAG-CORRIDOR",
                "width_m": 40,
                "note": "管廊上空限高/禁飞缓冲，航线绕行",
            },
        ),
        feature(
            "LineString",
            corridor_line,
            {
                "layer": "管廊",
                "name": "管廊中心线",
                "id": "DSS-MAG-CORRIDOR-CL",
                "width_m": 40,
            },
        ),
    ]

    # 5) 管制区：主起降周边管制圈 + 东北角管控区
    control = [
        feature(
            "Polygon",
            [circle_ring(lz_main[0], lz_main[1], 120.0)],
            {
                "layer": "管制区",
                "name": "LZ-A 起降管制区",
                "id": "DSS-MAG-CTRL-LZA",
                "radius_m": 120,
                "rule": "起降优先，过境航线避让",
            },
        ),
        feature(
            "Polygon",
            [circle_ring(lz_alt[0], lz_alt[1], 100.0)],
            {
                "layer": "管制区",
                "name": "LZ-B 备降管制区",
                "id": "DSS-MAG-CTRL-LZB",
                "radius_m": 100,
                "rule": "备降优先",
            },
        ),
        feature(
            "Polygon",
            [rect_ring(117.196, 31.857, 117.200, 31.860)],
            {
                "layer": "管制区",
                "name": "东北角敏感管制区",
                "id": "DSS-MAG-CTRL-NE",
                "rule": "禁入低空盘旋，仅允许通道穿越",
            },
        ),
    ]

    # 6) 高度层：三层作业高度面（相对地面）
    # 内缩 60m 作为高度层投影面，避免贴边
    alt_ring = buffer_ring(PROJECT_RING, -60.0)
    altitude_defs = [
        ("L1-贴地扫测层", 50, "DSS-MAG-ALT-50", "磁测主作业高度"),
        ("L2-加密复核层", 80, "DSS-MAG-ALT-80", "异常复核 / 加密航线"),
        ("L3-过顶巡视层", 120, "DSS-MAG-ALT-120", "态势巡视与通信中继"),
    ]
    altitudes = []
    for name, agl, aid, note in altitude_defs:
        altitudes.append(
            feature(
                "Polygon",
                [alt_ring],
                {
                    "layer": "高度层",
                    "name": name,
                    "id": aid,
                    "agl_m": agl,
                    "note": note,
                },
            )
        )

    # 7) 作业航线：南北向梳状航线，线距 80m，避开管廊中心 ±30m
    route_feats = []
    inset = 90.0
    lon_start = LON_MIN + inset / M_LON
    lon_end = LON_MAX - inset / M_LON
    lat_bot = LAT_MIN + inset / M_LAT
    lat_top = LAT_MAX - inset / M_LAT
    spacing = 80.0
    idx = 0
    lon = lon_start
    corridor_keepout = 30.0 / M_LAT
    while lon <= lon_end + 1e-12:
        # 南北向，遇管廊打断成两段
        seg_south = [
            [lon, lat_bot],
            [lon, corridor_lat - corridor_keepout],
        ]
        seg_north = [
            [lon, corridor_lat + corridor_keepout],
            [lon, lat_top],
        ]
        for seg, tag in ((seg_south, "S"), (seg_north, "N")):
            idx += 1
            route_feats.append(
                feature(
                    "LineString",
                    seg,
                    {
                        "layer": "作业航线",
                        "name": "磁测航线-%02d%s" % (idx, tag),
                        "id": "DSS-MAG-ROUTE-%02d%s" % (idx, tag),
                        "spacing_m": spacing,
                        "agl_m": 50,
                        "pattern": "lawnmower-NS",
                    },
                )
            )
        lon += spacing / M_LON

    # 连接进出场航线：主起降 → 西南首条航线起点；东北末条 → 备降
    if route_feats:
        first = route_feats[0]["geometry"]["coordinates"][0]
        last = route_feats[-1]["geometry"]["coordinates"][-1]
        route_feats.insert(
            0,
            feature(
                "LineString",
                [[lz_main[0], lz_main[1]], first],
                {
                    "layer": "作业航线",
                    "name": "进场航线",
                    "id": "DSS-MAG-ROUTE-IN",
                    "agl_m": 50,
                    "pattern": "ingress",
                },
            ),
        )
        route_feats.append(
            feature(
                "LineString",
                [last, [lz_alt[0], lz_alt[1]]],
                {
                    "layer": "作业航线",
                    "name": "返场航线",
                    "id": "DSS-MAG-ROUTE-OUT",
                    "agl_m": 50,
                    "pattern": "egress",
                },
            )
        )

    # 8) 标注
    labels = [
        feature("Point", [CENTER_LON, CENTER_LAT], {
            "layer": "标注", "name": "大蜀山地磁采集作业区", "id": "DSS-MAG-LBL-TITLE", "kind": "title"
        }),
        feature("Point", [lz_main[0], lz_main[1]], {
            "layer": "标注", "name": "主起降点 LZ-A", "id": "DSS-MAG-LBL-LZA", "kind": "pad"
        }),
        feature("Point", [lz_alt[0], lz_alt[1]], {
            "layer": "标注", "name": "备降点 LZ-B", "id": "DSS-MAG-LBL-LZB", "kind": "pad"
        }),
        feature("Point", [CENTER_LON, corridor_lat], {
            "layer": "标注", "name": "综合管廊", "id": "DSS-MAG-LBL-CORRIDOR", "kind": "corridor"
        }),
        feature("Point", [117.198, 31.8585], {
            "layer": "标注", "name": "东北角管制区", "id": "DSS-MAG-LBL-CTRL-NE", "kind": "control"
        }),
        feature("Point", [117.181, 31.8595], {
            "layer": "标注", "name": "安全边界", "id": "DSS-MAG-LBL-SAFETY", "kind": "safety"
        }),
        feature("Point", [117.190, 31.8512], {
            "layer": "标注", "name": "作业航线(线距80m/高度50m)", "id": "DSS-MAG-LBL-ROUTE", "kind": "route"
        }),
        feature("Point", [117.190, 31.8590], {
            "layer": "标注", "name": "高度层 L1/L2/L3 = 50/80/120m", "id": "DSS-MAG-LBL-ALT", "kind": "altitude"
        }),
    ]

    return {
        "project_area": fc(project, "项目区"),
        "takeoff_landing": fc(takeoff, "起降点"),
        "corridor": fc(corridor, "管廊"),
        "control_zone": fc(control, "管制区"),
        "altitude_layers": fc(altitudes, "高度层"),
        "flight_routes": fc(route_feats, "作业航线"),
        "safety_boundary": fc(safety, "安全边界"),
        "annotations": fc(labels, "标注"),
    }


def write_geojson(layers: Dict[str, dict]) -> None:
    os.makedirs(DATA_DIR, exist_ok=True)
    all_feats = []
    for key, collection in layers.items():
        path = os.path.join(DATA_DIR, "%s.geojson" % key)
        with open(path, "w", encoding="utf-8") as f:
            json.dump(collection, f, ensure_ascii=False, indent=2)
        print("wrote", path)
        for feat in collection["features"]:
            all_feats.append(feat)

    combined = fc(all_feats, "大蜀山地磁采集作业区_全图层")
    with open(os.path.join(DATA_DIR, "all_layers.geojson"), "w", encoding="utf-8") as f:
        json.dump(combined, f, ensure_ascii=False, indent=2)

    mission = {
        "id": "DSS-MAG-2026",
        "name": "大蜀山地磁采集作业区",
        "region": "合肥大蜀山",
        "crs": "EPSG:4326",
        "bbox": [LON_MIN, LAT_MIN, LON_MAX, LAT_MAX],
        "corners": PROJECT_RING[:-1],
        "center": [CENTER_LON, CENTER_LAT],
        "height_base_m": HEIGHT_BASE,
        "layers": [
            {"key": k, "name": v["name"], "feature_count": len(v["features"]), "file": "%s.geojson" % k}
            for k, v in layers.items()
        ],
        "survey": {
            "pattern": "lawnmower-NS",
            "line_spacing_m": 80,
            "primary_agl_m": 50,
            "altitude_bands_m": [50, 80, 120],
            "safety_buffer_m": 80,
            "corridor_width_m": 40,
        },
        "ue": {
            "tileset": "Content/CesiumData/mag_survey_dashushan/tileset.json",
            "place_script": "Scripts/place_mag_survey_dashushan.py",
        },
    }
    with open(os.path.join(DATA_DIR, "mission_area.json"), "w", encoding="utf-8") as f:
        json.dump(mission, f, ensure_ascii=False, indent=2)
    print("wrote", os.path.join(DATA_DIR, "mission_area.json"))


# ---------- 3D Tiles ----------
def llh_to_ecef(lon, lat, h=0.0):
    lo, la = math.radians(lon), math.radians(lat)
    s, c = math.sin(la), math.cos(la)
    N = A / math.sqrt(1.0 - E2 * s * s)
    return (
        (N + h) * c * math.cos(lo),
        (N + h) * c * math.sin(lo),
        (N * (1.0 - E2) + h) * s,
    )


def enu_basis(lon, lat):
    lo, la = math.radians(lon), math.radians(lat)
    slo, clo, sla, cla = math.sin(lo), math.cos(lo), math.sin(la), math.cos(la)
    east = (-slo, clo, 0.0)
    north = (-sla * clo, -sla * slo, cla)
    up = (cla * clo, cla * slo, sla)
    return east, north, up


def to_local(p, origin, east, north, up):
    dx, dy, dz = p[0] - origin[0], p[1] - origin[1], p[2] - origin[2]
    return (
        dx * east[0] + dy * east[1] + dz * east[2],
        dx * north[0] + dy * north[1] + dz * north[2],
        dx * up[0] + dy * up[1] + dz * up[2],
    )


def point_in_tri(p, a, b, c):
    def sign(p1, p2, p3):
        return (p1[0] - p3[0]) * (p2[1] - p3[1]) - (p2[0] - p3[0]) * (p1[1] - p3[1])

    d1, d2, d3 = sign(p, a, b), sign(p, b, c), sign(p, c, a)
    if abs(d1) < 1e-9 or abs(d2) < 1e-9 or abs(d3) < 1e-9:
        return False
    return not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0))


def triangulate_ring(pts):
    poly = pts[:]
    if len(poly) > 1 and poly[0] == poly[-1]:
        poly.pop()
    if len(poly) < 3:
        return []
    area = sum(
        poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1]
        for i in range(len(poly))
    )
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


def ribbon(coords_lonlat, origin, east, north, up, width, lift, color):
    pts = []
    for lon, lat in coords_lonlat:
        ecef = llh_to_ecef(lon, lat, HEIGHT_BASE + lift)
        x, y, _ = to_local(ecef, origin, east, north, up)
        pts.append((x, y))
    if len(pts) < 2:
        return [], []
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
    verts, cols = [], []
    for i in range(n - 1):
        for tri in ((left[i], right[i], right[i + 1]), (left[i], right[i + 1], left[i + 1])):
            for v in tri:
                verts.append(v)
                cols.append(color)
    return verts, cols


def polygon_verts(coords_lonlat, origin, east, north, up, lift, color):
    verts, cols = [], []
    for ring in coords_lonlat:
        xy = []
        for lon, lat in ring:
            # ring may be [lon,lat] or with altitude
            ecef = llh_to_ecef(lon, lat, HEIGHT_BASE + lift)
            x, y, _ = to_local(ecef, origin, east, north, up)
            xy.append((x, y))
        for a, b, c in triangulate_ring(xy):
            for v in ((a[0], a[1], lift), (b[0], b[1], lift), (c[0], c[1], lift)):
                verts.append(v)
                cols.append(color)
    return verts, cols


def disc_marker(lon, lat, origin, east, north, up, radius_m, lift, color, n=16):
    ring = circle_ring(lon, lat, radius_m, n)
    return polygon_verts([ring], origin, east, north, up, lift, color)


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
        "asset": {"version": "2.0", "generator": "MagSurvey Dashushan"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0}],
        "meshes": [{
            "primitives": [{
                "attributes": {"POSITION": 0, "COLOR_0": 1},
                "material": 0,
                "mode": 4,
            }]
        }],
        "materials": [{
            "pbrMetallicRoughness": {
                "baseColorFactor": [1.0, 1.0, 1.0, alpha],
                "metallicFactor": 0.0,
                "roughnessFactor": 1.0,
            },
            "doubleSided": True,
            "alphaMode": "BLEND" if alpha < 1.0 else "OPAQUE",
        }],
        "buffers": [{"byteLength": len(pos) + len(col)}],
        "bufferViews": [
            {"buffer": 0, "byteOffset": 0, "byteLength": len(pos), "target": 34962},
            {"buffer": 0, "byteOffset": len(pos), "byteLength": len(col), "target": 34962},
        ],
        "accessors": [
            {
                "bufferView": 0,
                "componentType": 5126,
                "count": count,
                "type": "VEC3",
                "min": [min(v[0] for v in verts), min(v[1] for v in verts), min(v[2] for v in verts)],
                "max": [max(v[0] for v in verts), max(v[1] for v in verts), max(v[2] for v in verts)],
            },
            {"bufferView": 1, "componentType": 5121, "count": count, "type": "VEC4", "normalized": True},
        ],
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
    xs = [v[0] for v in verts]
    ys = [v[1] for v in verts]
    zs = [v[2] for v in verts]
    cx = (min(xs) + max(xs)) / 2
    cy = (min(ys) + max(ys)) / 2
    cz = (min(zs) + max(zs)) / 2
    hx = (max(xs) - min(xs)) / 2
    hy = (max(ys) - min(ys)) / 2
    hz = (max(zs) - min(zs)) / 2
    return [cx, cy, cz, hx, 0, 0, 0, hy, 0, 0, 0, hz]


def transform_matrix(origin, east, north, up):
    return [
        east[0], east[1], east[2], 0,
        north[0], north[1], north[2], 0,
        up[0], up[1], up[2], 0,
        origin[0], origin[1], origin[2], 1,
    ]


LAYER_STYLE = {
    # name: (poly_color, line_color, poly_lift, line_lift, line_width, alpha)
    "项目区": ((0, 200, 255), (0, 230, 255), 3.0, 4.0, 6.0, 0.28),
    "安全边界": ((255, 82, 82), (255, 60, 60), 3.5, 5.0, 8.0, 0.22),
    "管制区": ((255, 152, 0), (255, 170, 40), 4.0, 5.0, 5.0, 0.30),
    "管廊": ((171, 71, 188), (186, 104, 200), 4.5, 6.0, 12.0, 0.35),
    "起降点": ((76, 175, 80), (129, 199, 132), 5.0, 6.0, 4.0, 0.55),
    "作业航线": ((255, 214, 0), (255, 235, 59), 50.0, 50.0, 4.0, 0.90),
    "高度层": ((3, 169, 244), (3, 169, 244), 50.0, 50.0, 3.0, 0.12),
    "标注": ((255, 255, 255), (255, 255, 255), 8.0, 8.0, 3.0, 0.95),
}


def build_tiles(layers: Dict[str, dict]) -> None:
    os.makedirs(OUT_DIR, exist_ok=True)
    origin = llh_to_ecef(CENTER_LON, CENTER_LAT, 0.0)
    east, north, up = enu_basis(CENTER_LON, CENTER_LAT)

    children = []
    allverts: List[Vec3] = []

    # 按图层拆 GLB，便于在 UE 里按需开关（通过多 content 或后续拆 tileset）
    for key, collection in layers.items():
        layer_name = collection["name"]
        style = LAYER_STYLE.get(layer_name, ((200, 200, 200), (220, 220, 220), 3.0, 4.0, 4.0, 0.4))
        poly_c, line_c, poly_lift, line_lift, line_w, alpha = style
        verts: List[Vec3] = []
        cols: List[Color] = []

        for feat in collection["features"]:
            g = feat["geometry"]
            props = feat.get("properties") or {}
            gtype = g["type"]
            if layer_name == "高度层":
                # 高度层用 agl 抬升
                lift = float(props.get("agl_m", 50))
                # 半透明面略区分
                agl = int(props.get("agl_m", 50))
                if agl >= 120:
                    poly_c = (33, 150, 243)
                elif agl >= 80:
                    poly_c = (3, 169, 244)
                else:
                    poly_c = (0, 188, 212)
                alpha_use = 0.10
                v, c = polygon_verts(g["coordinates"], origin, east, north, up, lift, poly_c)
                verts.extend(v)
                cols.extend(c)
                # 边框
                ring = g["coordinates"][0]
                bv, bc = ribbon(ring, origin, east, north, up, 3.0, lift + 0.5, poly_c)
                verts.extend(bv)
                cols.extend(bc)
                continue

            if gtype == "Polygon":
                lift = poly_lift
                v, c = polygon_verts(g["coordinates"], origin, east, north, up, lift, poly_c)
                verts.extend(v)
                cols.extend(c)
                # 外环描边
                ring = g["coordinates"][0]
                bv, bc = ribbon(ring, origin, east, north, up, max(2.0, line_w * 0.5), lift + 0.8, line_c)
                verts.extend(bv)
                cols.extend(bc)
            elif gtype == "LineString":
                lift = line_lift
                # 作业航线抬到作业高度
                if layer_name == "作业航线":
                    lift = float(props.get("agl_m", 50))
                v, c = ribbon(g["coordinates"], origin, east, north, up, line_w, lift, line_c)
                verts.extend(v)
                cols.extend(c)
            elif gtype == "Point":
                lon, lat = g["coordinates"][0], g["coordinates"][1]
                radius = 18.0 if layer_name == "标注" else 12.0
                v, c = disc_marker(lon, lat, origin, east, north, up, radius, poly_lift + 2.0, line_c)
                verts.extend(v)
                cols.extend(c)

        if not verts:
            continue
        uri = "%s.glb" % key
        write_glb(os.path.join(OUT_DIR, uri), verts, cols, alpha=alpha)
        children.append({
            "boundingVolume": {"box": box_from_verts(verts)},
            "geometricError": 0.0,
            "refine": "ADD",
            "content": {"uri": uri},
        })
        allverts.extend(verts)
        print("  %-22s %6d verts" % (uri, len(verts)))

    tileset = {
        "asset": {"version": "1.1", "tilesetVersion": "dashushan-mag-1.0"},
        "geometricError": 500.0,
        "root": {
            "transform": transform_matrix(origin, east, north, up),
            "boundingVolume": {"box": box_from_verts(allverts)},
            "geometricError": 0.0,
            "refine": "ADD",
            "children": children,
        },
        "extras": {
            "name": "大蜀山地磁采集作业区",
            "center": [CENTER_LON, CENTER_LAT],
            "bbox": [LON_MIN, LAT_MIN, LON_MAX, LAT_MAX],
            "layers": list(layers.keys()),
        },
    }
    with open(os.path.join(OUT_DIR, "tileset.json"), "w", encoding="utf-8") as f:
        json.dump(tileset, f, ensure_ascii=False, indent=2)

    readme = """# 大蜀山地磁采集作业区 — UE 加载说明

## 范围
四角（WGS84）：
- 117.18, 31.86
- 117.18, 31.85
- 117.20, 31.85
- 117.20, 31.86

## 图层
项目区 / 起降点 / 管廊 / 管制区 / 高度层(50/80/120m) / 作业航线 / 安全边界 / 标注

## 在 Cesium for Unreal 中加载
1. 打开 `GameMap`
2. 放置 `Cesium3DTileset`，Source = From Url
3. URL 填：
   `file:///D:/UrealEngie/gameBaseFatapro/Content/CesiumData/mag_survey_dashushan/tileset.json`
4. 或在编辑器运行：
   `py "D:/UrealEngie/gameBaseFatapro/Scripts/place_mag_survey_dashushan.py"`

## 源数据
`Data/MagSurvey_Dashushan/`（GeoJSON + mission_area.json）

## 重建
```
python Tools/MagSurvey/build_dashushan_mag_survey.py
```
"""
    with open(os.path.join(OUT_DIR, "UE加载说明.md"), "w", encoding="utf-8") as f:
        f.write(readme)
    print("wrote", os.path.join(OUT_DIR, "tileset.json"))


def main():
    layers = build_layers()
    write_geojson(layers)
    print("building 3D Tiles ->", OUT_DIR)
    build_tiles(layers)
    print("DONE center=%.5f,%.5f" % (CENTER_LON, CENTER_LAT))


if __name__ == "__main__":
    main()
