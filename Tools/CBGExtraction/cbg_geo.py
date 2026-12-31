# -*- coding: utf-8 -*-
"""Shared geometry / TIF georef helpers for CBG P1+P2 offline pipeline."""
from __future__ import annotations

import math
from typing import Iterable, List, Optional, Sequence, Tuple

Point = Tuple[float, float]

# --- WGS84 / Cesium ENU (same contract as shp_to_pcg_catalog.py) ---
WGS84_A = 6378137.0
WGS84_E2 = 0.00669437999014
MERC = 20037508.342789244

# D:\地图.tif — hardcoded georef used by Scripts/extract_aerial_roof_features.py
TIF_DEFAULT = r"D:\地图.tif"
TIF_TIE_X = 13045222.023612456
TIF_TIE_Y = 3745014.1366126356
TIF_PIXEL_M = 0.2985821417389814

SHP_DEFAULT = r"E:\_UE5课件\地理空间数字云poi86.com\蜀山区shp\蜀山区_建筑_百度.shp"
ORIGIN_LON = 117.170790
ORIGIN_LAT = 31.840590
ORIGIN_H = 284.0
GROUND_ALT = 19.65


def ecef_of(lon_deg: float, lat_deg: float, h: float):
    lo, la = math.radians(lon_deg), math.radians(lat_deg)
    sl, cl = math.sin(lo), math.cos(lo)
    sp, cp = math.sin(la), math.cos(la)
    n = WGS84_A / math.sqrt(1.0 - WGS84_E2 * sp * sp)
    return ((n + h) * cp * cl, (n + h) * cp * sl, (n * (1.0 - WGS84_E2) + h) * sp)


def enu_basis(lon_deg: float, lat_deg: float):
    lo, la = math.radians(lon_deg), math.radians(lat_deg)
    sl, cl = math.sin(lo), math.cos(lo)
    sp, cp = math.sin(la), math.cos(la)
    return ((-sl, cl, 0.0),
            (-sp * cl, -sp * sl, cp),
            (cp * cl, cp * sl, sp))


def ecef_to_llh(x, y, z):
    p = math.hypot(x, y)
    lon = math.atan2(y, x)
    lat = math.atan2(z, p * (1.0 - WGS84_E2))
    h = 0.0
    for _ in range(12):
        sp = math.sin(lat)
        n = WGS84_A / math.sqrt(1.0 - WGS84_E2 * sp * sp)
        h = p / max(math.cos(lat), 1e-12) - n
        new_lat = math.atan2(z, p * (1.0 - WGS84_E2 * n / (n + h)))
        if abs(new_lat - lat) < 1e-14:
            lat = new_lat
            break
        lat = new_lat
    return math.degrees(lon), math.degrees(lat), h


def llh_to_enu(lon, lat, h, origin_ecef, basis):
    e, n, u = basis
    p = ecef_of(lon, lat, h)
    d = (p[0] - origin_ecef[0], p[1] - origin_ecef[1], p[2] - origin_ecef[2])
    return (d[0] * e[0] + d[1] * e[1] + d[2] * e[2],
            d[0] * n[0] + d[1] * n[1] + d[2] * n[2],
            d[0] * u[0] + d[1] * u[1] + d[2] * u[2])


def enu_to_llh(E, N, U, origin_ecef, basis):
    e, n, u = basis
    x = origin_ecef[0] + E * e[0] + N * n[0] + U * u[0]
    y = origin_ecef[1] + E * e[1] + N * n[1] + U * u[1]
    z = origin_ecef[2] + E * e[2] + N * n[2] + U * u[2]
    return ecef_to_llh(x, y, z)


def mercator(lon: float, lat: float) -> Point:
    x = lon / 180.0 * MERC
    lat_r = math.radians(lat)
    y = math.log(math.tan(math.pi / 4.0 + lat_r / 2.0)) / math.pi * MERC
    return x, y


def lonlat_to_tif_pixel(
    lon: float,
    lat: float,
    tie_x: float = TIF_TIE_X,
    tie_y: float = TIF_TIE_Y,
    pixel_m: float = TIF_PIXEL_M,
) -> Point:
    x, y = mercator(lon, lat)
    return (x - tie_x) / pixel_m, (tie_y - y) / pixel_m


def tif_pixel_bounds(width: int, height: int) -> Tuple[float, float, float, float]:
    """Return (col0, row0, col1, row1) inclusive image bounds in pixel space."""
    return 0.0, 0.0, float(width - 1), float(height - 1)


def point_in_tif(col: float, row: float, width: int, height: int, margin: float = 0.0) -> bool:
    return margin <= col < (width - margin) and margin <= row < (height - margin)


def exterior_ring(shape) -> List[Point]:
    pts = list(shape.points)
    if not pts:
        return []
    if shape.parts and len(shape.parts) > 1:
        pts = pts[shape.parts[0]: shape.parts[1]]
    if len(pts) >= 2 and pts[0] == pts[-1]:
        pts = pts[:-1]
    return [(float(p[0]), float(p[1])) for p in pts]


def perimeter(pts: Sequence[Point]) -> float:
    if len(pts) < 2:
        return 0.0
    total = 0.0
    for i in range(len(pts)):
        x0, y0 = pts[i]
        x1, y1 = pts[(i + 1) % len(pts)]
        total += math.hypot(x1 - x0, y1 - y0)
    return total


def shoelace(pts: Sequence[Point]):
    n = len(pts)
    if n < 3:
        return 0.0, (pts[0] if pts else (0.0, 0.0))
    a = cx = cy = 0.0
    for i in range(n):
        x0, y0 = pts[i]
        x1, y1 = pts[(i + 1) % n]
        cr = x0 * y1 - x1 * y0
        a += cr
        cx += (x0 + x1) * cr
        cy += (y0 + y1) * cr
    a *= 0.5
    if abs(a) < 1e-9:
        return 0.0, (sum(p[0] for p in pts) / n, sum(p[1] for p in pts) / n)
    return abs(a), (cx / (6.0 * a), cy / (6.0 * a))


def convex_hull(pts: Sequence[Point]) -> List[Point]:
    pts = sorted(set(pts))
    if len(pts) <= 1:
        return list(pts)

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    lower: List[Point] = []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    upper: List[Point] = []
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]


def min_area_rect(pts: Sequence[Point]):
    hull = convex_hull(pts)
    if not hull:
        return None
    if len(hull) < 3:
        xs = [p[0] for p in hull]
        ys = [p[1] for p in hull]
        return {
            "w": max(xs) - min(xs),
            "d": max(ys) - min(ys),
            "yaw_deg": 0.0,
            "cx": sum(xs) / len(xs),
            "cy": sum(ys) / len(ys),
            "area": (max(xs) - min(xs)) * (max(ys) - min(ys)),
        }
    best = None
    n = len(hull)
    for i in range(n):
        ax, ay = hull[i]
        bx, by = hull[(i + 1) % n]
        ang = math.atan2(by - ay, bx - ax)
        ca, sa = math.cos(-ang), math.sin(-ang)
        rot = [(x * ca - y * sa, x * sa + y * ca) for x, y in hull]
        xs = [p[0] for p in rot]
        ys = [p[1] for p in rot]
        w, d = max(xs) - min(xs), max(ys) - min(ys)
        area = w * d
        if best is None or area < best["area"]:
            cx, cy = (max(xs) + min(xs)) / 2.0, (max(ys) + min(ys)) / 2.0
            ca2, sa2 = math.cos(ang), math.sin(ang)
            best = {
                "w": w,
                "d": d,
                "yaw_deg": math.degrees(ang),
                "cx": cx * ca2 - cy * sa2,
                "cy": cx * sa2 + cy * ca2,
                "area": area,
            }
    return best


def geometric_features(ring_lonlat: Sequence[Point], height_m: float, origin_ecef, basis) -> dict:
    """Compute P1 geometric feature pack for one footprint (lon/lat ring)."""
    enu2 = [llh_to_enu(lon, lat, 0.0, origin_ecef, basis)[:2] for lon, lat in ring_lonlat]
    area_m2, (cx_e, cy_n) = shoelace(enu2)
    peri = perimeter(enu2)
    rect = min_area_rect(enu2) or {"w": 1.0, "d": 1.0, "yaw_deg": 0.0, "cx": cx_e, "cy": cy_n, "area": 1.0}
    w = max(float(rect["w"]), 0.1)
    d = max(float(rect["d"]), 0.1)
    h = max(float(height_m), 0.1)
    aspect = max(w, d) / min(w, d)
    rectangularity = area_m2 / max(w * d, 1e-6)
    compactness = (4.0 * math.pi * area_m2) / max(peri * peri, 1e-6) if peri > 0 else 0.0
    floors = max(1, int(round(h / 3.3)))
    cen_lon, cen_lat, _ = enu_to_llh(cx_e, cy_n, 0.0, origin_ecef, basis)
    obb_lon, obb_lat, _ = enu_to_llh(rect["cx"], rect["cy"], 0.0, origin_ecef, basis)
    return {
        "w_m": round(w, 3),
        "d_m": round(d, 3),
        "h_m": round(h, 3),
        "area_m2": round(area_m2, 3),
        "perimeter_m": round(peri, 3),
        "aspect_ratio": round(aspect, 4),
        "rectangularity": round(min(rectangularity, 1.5), 4),
        "compactness": round(min(compactness, 1.5), 4),
        "yaw_deg": round(float(rect["yaw_deg"]), 3),
        "ring_pts": len(ring_lonlat),
        "floors_est": floors,
        "log_area": round(math.log10(max(area_m2, 1.0)), 4),
        "log_w": round(math.log10(w), 4),
        "log_d": round(math.log10(d), 4),
        "log_h": round(math.log10(h), 4),
        "centroid_lon": round(cen_lon, 8),
        "centroid_lat": round(cen_lat, 8),
        "obb_lon": round(obb_lon, 8),
        "obb_lat": round(obb_lat, 8),
    }


# Feature columns used by P2 clustering (geometric primary; roof as weak).
CLUSTER_FEATURE_COLS = [
    "log_area",
    "log_w",
    "log_d",
    "log_h",
    "aspect_ratio",
    "rectangularity",
    "compactness",
    "ring_pts_norm",
    "roof_ratio",
    "red_ratio",
    "gray_ratio",
    "dark_ratio",
]

# Higher weight on pure geometry; roof is assistive.
CLUSTER_FEATURE_WEIGHTS = {
    "log_area": 1.2,
    "log_w": 1.0,
    "log_d": 1.0,
    "log_h": 1.4,
    "aspect_ratio": 1.3,
    "rectangularity": 1.1,
    "compactness": 1.1,
    "ring_pts_norm": 0.6,
    "roof_ratio": 0.35,
    "red_ratio": 0.25,
    "gray_ratio": 0.25,
    "dark_ratio": 0.25,
}