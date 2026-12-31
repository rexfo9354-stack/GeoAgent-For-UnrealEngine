# -*- coding: utf-8 -*-
"""
蜀山区 shp 建筑 -> 逐栋参数清单 + 可直接喂 PCG 的 CSV（离线验证）

把 ESRI Shapefile 的「一栋楼 = 一个 Polygon」直接转成逐栋参数：
  - 轮廓点：原始 lon/lat、ENU 米制、UE 世界平面坐标(cm) 三套
  - height：来自 dbf 的真实楼高
  - 中心经纬高：质心 lon/lat + 地面高程 + 中心高(ground + h/2)
  - OBB：最小面积矩形 -> w/d/yaw，UE yaw = -ENU yaw
  - UE 世界坐标：与 CesiumGeoReference 完全一致的 ECEF -> East/South/Up -> cm

坐标系已用场景实测锚点 c_12_19#693 校验：
  已知 lon/lat/alt/h -> 公式得 (876694.26, -134727.69, -22174.24)
  场景 CBG.Split.At  ->         (876699.62, -134728.52, -22174.23)
  Z 误差 0.01cm，水平 5.4cm/0.8cm（OBB 中心与几何点的正常差异）

用法:
  python shp_to_pcg_catalog.py [--shp PATH] [--out DIR] [--limit N]
      [--origin-lon 117.170790] [--origin-lat 31.840590] [--origin-h 284.0]
      [--ground-alt 19.65] [--b3dm-catalog PATH] [--sample-objectid N]

依赖: pyshp (shapefile)，其余全部标准库。
"""
import argparse
import csv
import json
import math
import os
import sys
from collections import defaultdict

import shapefile

# ---------------- WGS84 / Cesium 坐标 ----------------

WGS84_A = 6378137.0
WGS84_E2 = 0.00669437999014


def ecef_of(lon_deg, lat_deg, h):
    """大地坐标 -> ECEF (米)。必须用椭球，球近似会有 ~20km 偏差。"""
    lo, la = math.radians(lon_deg), math.radians(lat_deg)
    sl, cl = math.sin(lo), math.cos(lo)
    sp, cp = math.sin(la), math.cos(la)
    n = WGS84_A / math.sqrt(1.0 - WGS84_E2 * sp * sp)
    return ((n + h) * cp * cl, (n + h) * cp * sl, (n * (1.0 - WGS84_E2) + h) * sp)


def enu_basis(lon_deg, lat_deg):
    lo, la = math.radians(lon_deg), math.radians(lat_deg)
    sl, cl = math.sin(lo), math.cos(lo)
    sp, cp = math.sin(la), math.cos(la)
    return ((-sl, cl, 0.0),                    # East
            (-sp * cl, -sp * sl, cp),         # North
            (cp * cl, cp * sl, sp))           # Up


def ecef_to_llh(x, y, z):
    """ECEF -> 大地经纬高（迭代），用于往返验证。"""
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


def llh_to_enu(lon, lat, h, origin, basis):
    """相对 Georef 原点的 ENU 米制坐标。"""
    e, n, u = basis
    ref = origin
    p = ecef_of(lon, lat, h)
    d = (p[0] - ref[0], p[1] - ref[1], p[2] - ref[2])
    return (d[0] * e[0] + d[1] * e[1] + d[2] * e[2],
            d[0] * n[0] + d[1] * n[1] + d[2] * n[2],
            d[0] * u[0] + d[1] * u[1] + d[2] * u[2])


def enu_to_llh(E, N, U, origin_ecef, basis):
    """ENU 米制 -> 大地经纬高（相对原点），用于质心反算。"""
    e, n, u = basis
    x = origin_ecef[0] + E * e[0] + N * n[0] + U * u[0]
    y = origin_ecef[1] + E * e[1] + N * n[1] + U * u[1]
    z = origin_ecef[2] + E * e[2] + N * n[2] + U * u[2]
    return ecef_to_llh(x, y, z)


def llh_to_ue_world(lon, lat, h, origin_ecef, basis):
    """ECEF -> Cesium East/South/Up -> UE 世界坐标(cm)。已与编辑器实测对齐。"""
    E, N, U = llh_to_enu(lon, lat, h, origin_ecef, basis)
    return (E * 100.0, -N * 100.0, U * 100.0)  # X=East, Y=South, Z=Up, cm


# ---------------- 多边形几何 ----------------

def shoelace(pts):
    """返回 (面积, 质心)。pts: [(x,y)] 米制。"""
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


def convex_hull(pts):
    pts = sorted(set(pts))
    if len(pts) <= 1:
        return pts

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    lower = []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    upper = []
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]


def min_area_rect(pts):
    """最小面积外接矩形 -> dict(w,d,yaw_deg,cx,cy,area)，与 b3dm 清单口径一致。"""
    hull = convex_hull(pts)
    if not hull:
        return None
    if len(hull) < 3:
        xs = [p[0] for p in hull]
        ys = [p[1] for p in hull]
        return {'w': max(xs) - min(xs), 'd': max(ys) - min(ys), 'yaw_deg': 0.0,
                'cx': sum(xs) / len(xs), 'cy': sum(ys) / len(ys),
                'area': (max(xs) - min(xs)) * (max(ys) - min(ys))}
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
        if best is None or area < best['area']:
            cx, cy = (max(xs) + min(xs)) / 2.0, (max(ys) + min(ys)) / 2.0
            ca2, sa2 = math.cos(ang), math.sin(ang)
            best = {'w': w, 'd': d, 'yaw_deg': math.degrees(ang),
                    'cx': cx * ca2 - cy * sa2, 'cy': cx * sa2 + cy * ca2,
                    'area': area}
    return best


# ---------------- 主流程 ----------------

def ring_from_shape(shape):
    """取点数最多的环，去掉闭合重复末点。返回 (pts, n_rings)。"""
    parts = list(shape.parts)
    if not parts:
        parts = [0]
    rings = []
    for i, start in enumerate(parts):
        end = parts[i + 1] if i + 1 < len(parts) else len(shape.points)
        r = [(p[0], p[1]) for p in shape.points[start:end]]
        if len(r) > 1 and r[0] == r[-1]:
            r = r[:-1]
        if len(r) >= 3:
            rings.append(r)
    if not rings:
        return [], len(parts)
    return max(rings, key=len), len(parts)


def build_catalog(args):
    reader = shapefile.Reader(args.shp, encoding='utf-8')
    fields = [f[0] for f in reader.fields[1:]]
    idx = {name: i for i, name in enumerate(fields)}
    print('[shp] %s' % args.shp)
    print('[shp] records=%d  fields=%s' % (len(reader), fields))

    origin_ecef = ecef_of(args.origin_lon, args.origin_lat, args.origin_h)
    basis = enu_basis(args.origin_lon, args.origin_lat)

    total = len(reader) if args.limit <= 0 else min(args.limit, len(reader))
    buildings = []
    skipped = 0
    for i in range(total):
        shape = reader.shape(i)
        rec = reader.record(i)
        ring, n_rings = ring_from_shape(shape)
        if len(ring) < 3:
            skipped += 1
            continue

        raw_h = rec[idx['height']] if 'height' in idx else None
        try:
            h = float(raw_h) if raw_h is not None else 0.0
        except (TypeError, ValueError):
            h = 0.0
        if h <= 0:
            h = 3.0

        gml = str(rec[idx['gml_id']]) if 'gml_id' in idx else ''
        oid = rec[idx['objectid']] if 'objectid' in idx else i
        try:
            oid = int(oid)
        except (TypeError, ValueError):
            oid = i

        # 轮廓点：三套坐标
        fp_lonlat = [[round(p[0], 8), round(p[1], 8)] for p in ring]
        fp_enu = [llh_to_enu(p[0], p[1], 0.0, origin_ecef, basis) for p in ring]
        fp_ue = [[round(E * 100.0, 2), round(-N * 100.0, 2)] for E, N, _ in fp_enu]
        enu2 = [(E, N) for E, N, _ in fp_enu]

        area_m2, (cx_e, cy_n) = shoelace(enu2)
        rect = min_area_rect(enu2)

        # 中心：面积质心 -> 反算大地坐标
        cen_lon, cen_lat, _ = enu_to_llh(cx_e, cy_n, 0.0, origin_ecef, basis)
        # OBB 中心 -> 反算大地坐标（与现有 b3dm 清单同口径）
        obb_lon, obb_lat, _ = enu_to_llh(rect['cx'], rect['cy'], 0.0, origin_ecef, basis)

        ground_alt = args.ground_alt
        center_alt = ground_alt + h * 0.5
        ue_x, ue_y, ue_z = llh_to_ue_world(obb_lon, obb_lat, center_alt,
                                           origin_ecef, basis)

        b = {
            'id': 'bld_%d' % oid,
            'gml_id': gml,
            'objectid': oid,
            'lon': round(obb_lon, 8),
            'lat': round(obb_lat, 8),
            'alt': round(ground_alt, 3),
            'center_alt': round(center_alt, 3),
            'roof_alt': round(ground_alt + h, 3),
            'w': round(rect['w'], 2),
            'd': round(rect['d'], 2),
            'h': round(h, 2),
            'yaw_deg': round(rect['yaw_deg'], 2),
            'ue_yaw_deg': round(-rect['yaw_deg'], 2),
            'area_m2': round(area_m2, 2),
            'floors_est': max(1, round(h / 3.3)),
            'centroid_lon': round(cen_lon, 8),
            'centroid_lat': round(cen_lat, 8),
            'centroid_enu_m': [round(cx_e, 3), round(cy_n, 3)],
            'ue_x': round(ue_x, 2),
            'ue_y': round(ue_y, 2),
            'ue_z': round(ue_z, 2),
            'ring_pts': len(ring),
            'rings': n_rings,
            'footprint_lonlat': fp_lonlat,
            'footprint_enu_m': [[round(E, 3), round(N, 3)] for E, N, _ in fp_enu],
            'footprint_ue_cm': fp_ue,
        }
        buildings.append(b)
        if (i + 1) % 10000 == 0:
            print('  ... %d / %d' % (i + 1, total))

    reader.close()
    print('[shp] exported=%d  skipped(degenerate)=%d' % (len(buildings), skipped))
    return buildings


def write_csv(path, buildings):
    """一行一栋；Name 作为 UDataTable 的 RowName，其余为 PCG 点属性。"""
    cols = ['Name', 'UE_X', 'UE_Y', 'UE_Z', 'YawDeg',
            'W_m', 'D_m', 'H_m', 'Floors', 'Area_m2',
            'Lon', 'Lat', 'Alt', 'CenterAlt', 'CentroidLon', 'CentroidLat',
            'RingPts', 'GmlId', 'ObjectId']
    with open(path, 'w', encoding='utf-8', newline='') as f:
        w = csv.writer(f, lineterminator='\r\n')
        w.writerow(cols)
        for b in buildings:
            w.writerow([b['id'], b['ue_x'], b['ue_y'], b['ue_z'], b['ue_yaw_deg'],
                        b['w'], b['d'], b['h'], b['floors_est'], b['area_m2'],
                        b['lon'], b['lat'], b['alt'], b['center_alt'],
                        b['centroid_lon'], b['centroid_lat'],
                        b['ring_pts'], b['gml_id'], b['objectid']])
    return cols


def write_rowstruct(path):
    """UE 侧 CSV->UDataTable 必需的 RowStruct 定义（参考文件，不参与编译）。"""
    txt = '''// ============================================================================
// PCGBuildingRow.h —— 配合 shushan_buildings_pcg.csv 导入 UDataTable
//
// 用法：把本文件加入项目 Source 任一模块（如 gameBaseEditor），编译后在编辑器里
//       导入 shushan_buildings_pcg.csv，RowStruct 选 FPCGBuildingRow。
//       首列 Name 自动作为 RowName（DataTable.cpp:694），不要在本结构里声明。
//
// 然后 PCG Graph：Load Data Table -> 每行一个 FPCGPoint（PointData），
//   字段默认成为同名 Attribute。用 Make Vector(UE_X, UE_Y, UE_Z) 写到 $Position，
//   YawDeg 写到 Rotator，W_m/D_m/H_m 作为 Bounds/Scale，接 StaticMeshSpawner。
//
// 注意：所有长度单位：UE_X/Y/Z = 厘米；W_m/D_m/H_m/Alt = 米。
//       CRLF 换行、UTF-8 编码，UE 的 CSVImportFactory 可直接识别。
// ============================================================================
#pragma once

#include "Engine/DataTable.h"
#include "PCGBuildingRow.generated.h"

USTRUCT(BlueprintType)
struct FPCGBuildingRow : public FTableRowBase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite) double UE_X = 0.0;   // cm, East
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double UE_Y = 0.0;   // cm, South
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double UE_Z = 0.0;   // cm, Up
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double YawDeg = 0.0; // UE yaw
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double W_m = 0.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double D_m = 0.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double H_m = 0.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Floors = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double Area_m2 = 0.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double Lon = 0.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double Lat = 0.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double Alt = 0.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double CenterAlt = 0.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double CentroidLon = 0.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) double CentroidLat = 0.0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 RingPts = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FString GmlId;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ObjectId = 0;
};
'''
    with open(path, 'w', encoding='utf-8', newline='') as f:
        f.write(txt.replace('\n', '\r\n'))


def write_footprints_csv(path, buildings):
    """长表：每个轮廓点一行，按 Name 分组即可在 UE 里重建多边形。"""
    with open(path, 'w', encoding='utf-8', newline='') as f:
        w = csv.writer(f, lineterminator='\r\n')
        w.writerow(['Name', 'Seq', 'Lon', 'Lat', 'ENU_E_m', 'ENU_N_m',
                    'UE_X_cm', 'UE_Y_cm', 'GroundAlt_m', 'H_m'])
        for b in buildings:
            for j, (p, en, ue) in enumerate(zip(b['footprint_lonlat'],
                                                b['footprint_enu_m'],
                                                b['footprint_ue_cm'])):
                w.writerow([b['id'], j, p[0], p[1], en[0], en[1],
                            ue[0], ue[1], b['alt'], b['h']])


def svg_single(b, path):
    """单栋：真实轮廓 + OBB 旋转框 + 质心十字 + 尺寸/高度标注。"""
    pts = b['footprint_enu_m']
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    minx, maxx, miny, maxy = min(xs), max(xs), min(ys), max(ys)
    w, h = maxx - minx, maxy - miny
    pad = max(w, h) * 0.28 + 1.0
    W, H = 720, 470
    LEFT = 320                       # 左栏参数文字区，右侧留给图形
    plot_w, plot_h = W - LEFT - 30, H - 130
    sc = min(plot_w / (w + 2 * pad), plot_h / (h + 2 * pad))
    center_x = LEFT + plot_w / 2.0
    center_y = 80 + (H - 120) / 2.0
    ox = center_x - (minx + maxx) / 2 * sc
    oy = center_y + (miny + maxy) / 2 * sc  # N 向上 -> SVG y 反

    def P(x, y):
        return (ox + x * sc, oy - y * sc)

    poly = ' '.join('%.2f,%.2f' % P(x, y) for x, y in pts)
    # OBB 四角（绕中心旋转 yaw）
    ang = math.radians(-b['yaw_deg'])
    ca, sa = math.cos(ang), math.sin(ang)
    cx, cy = (minx + maxx) / 2, (miny + maxy) / 2
    # 用真实 OBB 中心
    obb_c = None
    corners = []
    for dx, dy in [(-b['w'] / 2, -b['d'] / 2), (b['w'] / 2, -b['d'] / 2),
                   (b['w'] / 2, b['d'] / 2), (-b['w'] / 2, b['d'] / 2)]:
        corners.append(P(cx + dx * ca - dy * sa, cy + dx * sa + dy * ca))
    obb_poly = ' '.join('%.2f,%.2f' % c for c in corners)
    # 真实面积质心（ENU 米制，相对 Georef 原点）
    mp = P(*b['centroid_enu_m'])

    svg = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d">' % (W, H, W, H),
        '<rect width="%d" height="%d" fill="#ffffff"/>' % (W, H),
        '<text x="24" y="34" font-family="sans-serif" font-size="17" fill="#1a1a1a">单栋参数验证 · %s</text>' % b['id'],
        '<text x="24" y="56" font-family="sans-serif" font-size="13" fill="#666">真实 Polygon 轮廓 vs 最小面积 OBB</text>',
        '<polygon points="%s" fill="#26a69a" fill-opacity="0.22" stroke="#00897b" stroke-width="2"/>' % poly,
        '<polygon points="%s" fill="none" stroke="#e53935" stroke-width="1.6" stroke-dasharray="7 4"/>' % obb_poly,
    ]
    for k, (x, y) in enumerate(pts):
        px, py = P(x, y)
        svg.append('<circle cx="%.2f" cy="%.2f" r="3.2" fill="#00897b"/>' % (px, py))
        svg.append('<text x="%.2f" y="%.2f" font-family="sans-serif" font-size="10" fill="#00695c">%d</text>' % (px + 5, py - 5, k))
    svg.append('<circle cx="%.2f" cy="%.2f" r="4.5" fill="#e53935"/>' % (mp[0], mp[1]))
    svg.append('<text x="%.2f" y="%.2f" font-family="sans-serif" font-size="11" fill="#e53935">质心</text>' % (mp[0] + 7, mp[1] + 4))

    info = [
        '轮廓点数   %d' % b['ring_pts'],
        'W × D      %.2f × %.2f m' % (b['w'], b['d']),
        'height     %.2f m' % b['h'],
        '约层数     %d F' % b['floors_est'],
        '面积       %.2f m²' % b['area_m2'],
        'yaw(ENU)   %.2f°' % b['yaw_deg'],
        'yaw(UE)    %.2f°' % b['ue_yaw_deg'],
        '中心经纬   %.6f, %.6f' % (b['lon'], b['lat']),
        '中心高     %.2f m (地面 %.2f + h/2)' % (b['center_alt'], b['alt']),
        'UE 中心    (%.1f, %.1f, %.1f) cm' % (b['ue_x'], b['ue_y'], b['ue_z']),
    ]
    svg.append('<text x="24" y="88" font-family="monospace" font-size="11.5" fill="#333">')
    for k, line in enumerate(info):
        svg.append('<tspan x="24" dy="17">%s</tspan>' % line)
    svg.append('</text>')
    svg.append('<text x="24" y="%d" font-family="sans-serif" font-size="11" fill="#999">绿色=shp 真实轮廓  红色虚线=OBB  单位: 米(平面) / cm(UE)</text>' % (H - 18))
    svg.append('</svg>')
    open(path, 'w', encoding='utf-8').write('\n'.join(svg))


def _obb_poly_lonlat(b, P):
    """把一个 OBB 记录（w/d 米 + yaw）转成 lon/lat 角点。"""
    dlon = b['w'] / (111320.0 * math.cos(math.radians(b['lat'])))
    dlat = b['d'] / 110540.0
    ang = math.radians(-b.get('ue_yaw_deg', 0))
    ca, sa = math.cos(ang), math.sin(ang)
    corners = []
    for dx, dy in [(-dlon / 2, -dlat / 2), (dlon / 2, -dlat / 2),
                   (dlon / 2, dlat / 2), (-dlon / 2, dlat / 2)]:
        corners.append(P(b['lon'] + dx * ca - dy * sa,
                         b['lat'] + dx * sa + dy * ca))
    return ' '.join('%.2f,%.2f' % c for c in corners)


def svg_registration(shp_buildings, b3dm, path, bounds):
    """重叠区：shp 轮廓(青) + b3dm 白膜 OBB(红) 叠加，证明同一地理坐标系。

    shp_buildings 已由调用方做全区均匀采样，避免 shp 按空间排序导致只画出一角。
    """
    lon0, lat0, lon1, lat1 = bounds
    W, H = 680, 660
    TOP = 74  # 标题区留白，避免文字与图形重叠
    def P(lon, lat):
        return (40 + (lon - lon0) / (lon1 - lon0) * (W - 80),
                TOP + (lat1 - lat) / (lat1 - lat0) * (H - TOP - 46))

    svg = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d">' % (W, H, W, H),
        '<rect width="%d" height="%d" fill="#ffffff"/>' % (W, H),
    ]
    for b in shp_buildings:
        pts = b['footprint_lonlat']
        if not pts:
            continue
        poly = ' '.join('%.2f,%.2f' % P(p[0], p[1]) for p in pts)
        svg.append('<polygon points="%s" fill="#26a69a" fill-opacity="0.34" stroke="#00796b" stroke-width="0.7"/>' % poly)
    for b in b3dm:
        if not (lon0 <= b['lon'] <= lon1 and lat0 <= b['lat'] <= lat1):
            continue
        svg.append('<polygon points="%s" fill="none" stroke="#e53935" stroke-width="0.8" stroke-opacity="0.75"/>' % _obb_poly_lonlat(b, P))
    # 标题/页脚最后绘制，盖在图形之上
    svg.append('<rect x="0" y="0" width="%d" height="%d" fill="#ffffff"/>' % (W, TOP - 8))
    svg.append('<rect x="0" y="%d" width="%d" height="34" fill="#ffffff"/>' % (H - 34, W))
    svg.append('<text x="20" y="28" font-family="sans-serif" font-size="16" fill="#1a1a1a">配准验证 · shp 建筑轮廓 vs 场景 b3dm 白膜</text>')
    svg.append('<text x="20" y="50" font-family="sans-serif" font-size="12" fill="#666">青色=蜀山区 shp Polygon  红色=b3dm 清单 OBB  同一 WGS84 坐标系</text>')
    svg.append('<text x="20" y="68" font-family="sans-serif" font-size="11" fill="#999">shp 已全区均匀采样，非前 N 条；蜀山区东界为斜边，上半区仅 b3dm 有数据属正常</text>')
    svg.append('<text x="20" y="%d" font-family="sans-serif" font-size="11" fill="#999">范围 lon %.4f..%.4f / lat %.4f..%.4f</text>' % (H - 16, lon0, lon1, lat0, lat1))
    svg.append('</svg>')
    open(path, 'w', encoding='utf-8').write('\n'.join(svg))


def svg_registration_zoom(shp_buildings, b3dm, path, center, half_deg=0.0018):
    """局部放大：约 360m × 360m，展示单栋级对齐。"""
    clon, clat = center
    lon0, lat0, lon1, lat1 = clon - half_deg, clat - half_deg * 0.8, clon + half_deg, clat + half_deg * 0.8
    W, H = 680, 660
    TOP = 86
    def P(lon, lat):
        return (40 + (lon - lon0) / (lon1 - lon0) * (W - 80),
                TOP + (lat1 - lat) / (lat1 - lat0) * (H - TOP - 46))

    svg = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d">' % (W, H, W, H),
        '<rect width="%d" height="%d" fill="#ffffff"/>' % (W, H),
    ]
    nshp = 0
    for b in shp_buildings:
        if not (lon0 - 0.002 <= b['lon'] <= lon1 + 0.002 and lat0 - 0.002 <= b['lat'] <= lat1 + 0.002):
            continue
        pts = b['footprint_lonlat']
        poly = ' '.join('%.2f,%.2f' % P(p[0], p[1]) for p in pts)
        svg.append('<polygon points="%s" fill="#26a69a" fill-opacity="0.40" stroke="#00695c" stroke-width="1.6"/>' % poly)
        nshp += 1
    nbd = 0
    for b in b3dm:
        if not (lon0 - 0.002 <= b['lon'] <= lon1 + 0.002 and lat0 - 0.002 <= b['lat'] <= lat1 + 0.002):
            continue
        svg.append('<polygon points="%s" fill="none" stroke="#e53935" stroke-width="1.8"/>' % _obb_poly_lonlat(b, P))
        nbd += 1
    # 标题/页脚最后绘制，确保盖在图形之上
    svg.append('<rect x="0" y="0" width="%d" height="%d" fill="#ffffff"/>' % (W, TOP - 8))
    svg.append('<rect x="0" y="%d" width="%d" height="%d" fill="#ffffff"/>' % (H - 34, W, 34))
    svg.append('<text x="20" y="28" font-family="sans-serif" font-size="16" fill="#1a1a1a">单栋级配准 · 局部放大</text>')
    svg.append('<text x="20" y="50" font-family="sans-serif" font-size="12" fill="#666">青色=shp 真实 Polygon  红色=b3dm 白膜 OBB</text>')
    svg.append('<text x="20" y="70" font-family="sans-serif" font-size="11" fill="#999">中心 (%.6f, %.6f) · 视窗约 %.0fm</text>' % (clon, clat, half_deg * 2 * 96000))
    svg.append('<text x="20" y="%d" font-family="sans-serif" font-size="11" fill="#999">窗口内 shp=%d  b3dm=%d  单栋轮廓与白膜盒应基本重合</text>' % (H - 16, nshp, nbd))
    svg.append('</svg>')
    open(path, 'w', encoding='utf-8').write('\n'.join(svg))
    return nshp, nbd


def nearest_neighbor_stats(shp_sub, b3dm_sub):
    """重叠区中心点最近邻距离，量化两批数据的空间一致性。"""
    if not shp_sub or not b3dm_sub:
        return None
    cell = 0.001  # ~100m
    grid = defaultdict(list)
    for b in b3dm_sub:
        grid[(int(b['lon'] / cell), int(b['lat'] / cell))].append(b)
    dists = []
    for s in shp_sub:
        gx, gy = int(s['lon'] / cell), int(s['lat'] / cell)
        cand = []
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                cand.extend(grid.get((gx + dx, gy + dy), []))
        best = None
        for b in cand:
            dlon = (b['lon'] - s['lon']) * 111320.0 * math.cos(math.radians(s['lat']))
            dlat = (b['lat'] - s['lat']) * 110540.0
            d = math.hypot(dlon, dlat)
            if best is None or d < best:
                best = d
        if best is not None:
            dists.append(best)
    if not dists:
        return None
    dists.sort()
    return {'pairs': len(dists),
            'median_m': round(dists[len(dists) // 2], 2),
            'p25_m': round(dists[len(dists) // 4], 2),
            'p75_m': round(dists[len(dists) * 3 // 4], 2),
            'within_30m': sum(1 for d in dists if d <= 30),
            'within_100m': sum(1 for d in dists if d <= 100)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--shp', default=r'E:/_UE5课件/地理空间数字云poi86.com/蜀山区shp/蜀山区_建筑_百度')
    ap.add_argument('--out', default=r'E:/GBA/shp_pcg_out')
    ap.add_argument('--limit', type=int, default=0, help='0=全量')
    ap.add_argument('--origin-lon', type=float, default=117.170790)
    ap.add_argument('--origin-lat', type=float, default=31.840590)
    ap.add_argument('--origin-h', type=float, default=284.0)
    ap.add_argument('--ground-alt', type=float, default=19.65,
                    help='shp 无 Z，地面椭球高基准；可用 Cesium World Terrain 采样替换')
    ap.add_argument('--b3dm-catalog',
                    default=r'D:/UrealEngie/gameBaseFatapro/Saved/CesiumBuildingGenerator/cesium_buildings.json')
    ap.add_argument('--sample-objectid', type=int, default=0)
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    buildings = build_catalog(args)
    if not buildings:
        print('ERROR: 没有导出任何建筑')
        return 1

    # ---- 产物 1: 完整逐栋清单 ----
    cat_path = os.path.join(args.out, 'shushan_buildings_catalog.json')
    with open(cat_path, 'w', encoding='utf-8') as f:
        json.dump({
            'source': '蜀山区_建筑_百度.shp (POI86 / WGS84 EPSG:4326)',
            'count': len(buildings),
            'georef_origin': {'lon': args.origin_lon, 'lat': args.origin_lat, 'h': args.origin_h},
            'ground_alt_m': args.ground_alt,
            'ground_alt_note': 'shp 为 2D Polygon 无 Z；地面高程为基准值，贴地需用 Cesium World Terrain 采样逐栋替换',
            'coord_note': 'UE 世界坐标(cm): X=East, Y=South, Z=Up；中心高 = ground_alt + h/2，与 CBGSplitCatalog 契约一致',
            'buildings': buildings,
        }, f, ensure_ascii=False, separators=(',', ':'))
    print('[out] %s  (%.1f MB)' % (cat_path, os.path.getsize(cat_path) / 1048576))

    # ---- 产物 2: PCG 就绪 CSV ----
    csv_path = os.path.join(args.out, 'shushan_buildings_pcg.csv')
    cols = write_csv(csv_path, buildings)
    print('[out] %s  rows=%d cols=%d' % (csv_path, len(buildings), len(cols)))

    # ---- 产物 3: 轮廓点长表 ----
    fp_path = os.path.join(args.out, 'shushan_footprints.csv')
    write_footprints_csv(fp_path, buildings)
    print('[out] %s' % fp_path)

    # ---- 产物 4: UE RowStruct 定义 ----
    rowstruct_path = os.path.join(args.out, 'PCGBuildingRow.h.txt')
    write_rowstruct(rowstruct_path)
    print('[out] %s' % rowstruct_path)

    # ---- 验证 1: 锚点回归（公式 vs 场景实测） ----
    origin_ecef = ecef_of(args.origin_lon, args.origin_lat, args.origin_h)
    basis = enu_basis(args.origin_lon, args.origin_lat)
    ax, ay, az = llh_to_ue_world(117.26342045, 31.85270654, 29.4 + 78.04 / 2,
                                 origin_ecef, basis)
    measured = (876699.62, -134728.52, -22174.23)
    anchor = {'computed_ue': [round(ax, 2), round(ay, 2), round(az, 2)],
              'measured_ue': list(measured),
              'delta_cm': [round(ax - measured[0], 2), round(ay - measured[1], 2),
                           round(az - measured[2], 2)]}

    # ---- 验证 2: UE 坐标往返 ----
    rterr = []
    for b in buildings[:min(500, len(buildings))]:
        E, N, U = b['ue_x'] / 100.0, -b['ue_y'] / 100.0, b['ue_z'] / 100.0
        lo, la, hh = enu_to_llh(E, N, U, origin_ecef, basis)
        rterr.append(math.hypot((lo - b['lon']) * 111320.0 * math.cos(math.radians(b['lat'])),
                                (la - b['lat']) * 110540.0))
    roundtrip = {'samples': len(rterr), 'max_error_m': round(max(rterr), 6),
                 'mean_error_m': round(sum(rterr) / len(rterr), 6)}

    # ---- 验证 3: CSV 可解析 / 字段 / 数值 ----
    with open(csv_path, 'r', encoding='utf-8', newline='') as f:
        rows = list(csv.DictReader(f))
    numeric_ok = 0
    for r in rows:
        try:
            for k in ('UE_X', 'UE_Y', 'UE_Z', 'YawDeg', 'W_m', 'D_m', 'H_m',
                      'Floors', 'Area_m2', 'Lon', 'Lat', 'Alt'):
                v = float(r[k])
                if not math.isfinite(v):
                    raise ValueError
            numeric_ok += 1
        except (ValueError, KeyError, TypeError):
            pass
    csv_check = {'rows': len(rows), 'columns': cols,
                 'numeric_rows_ok': numeric_ok,
                 'all_finite': numeric_ok == len(rows),
                 'unique_names': len(set(r['Name'] for r in rows)) == len(rows)}

    # ---- 验证 4: 与 b3dm 白膜配准 ----
    reg = None
    try:
        bd = json.load(open(args.b3dm_catalog, encoding='utf-8'))['buildings']
        lon0, lat0, lon1, lat1 = 117.250025, 31.849987, 117.270745, 31.900001
        shp_sub = [b for b in buildings if lon0 <= b['lon'] <= lon1 and lat0 <= b['lat'] <= lat1]
        bd_sub = [b for b in bd if lon0 <= b['lon'] <= lon1 and lat0 <= b['lat'] <= lat1]
        nn = nearest_neighbor_stats(shp_sub, bd_sub)
        reg = {'overlap_bounds': [lon0, lat0, lon1, lat1],
               'shp_in_overlap': len(shp_sub), 'b3dm_in_overlap': len(bd_sub),
               'nearest_neighbor': nn}
        # 均匀采样覆盖整个重叠区（shp 按空间排序存储，取前 N 条只会出现一角）
        step = max(1, len(shp_sub) // 1800)
        shp_sample = shp_sub[::step][:1800]
        reg_path = os.path.join(args.out, 'registration.svg')
        svg_registration(shp_sample, bd_sub, reg_path, (lon0, lat0, lon1, lat1))
        print('[out] %s  (shp sampled=%d)' % (reg_path, len(shp_sample)))

        # 局部放大：挑最近邻距离最小的一栋 shp 附近，展示单栋级对齐
        zoom_path = os.path.join(args.out, 'registration_zoom.svg')
        if shp_sub:
            # 取重叠区经度中位数处的一栋，保证 shp/b3dm 都较密集
            sb = sorted(shp_sub, key=lambda b: b['lon'])
            zoom_center = sb[len(sb) // 2]
            ns, nb = svg_registration_zoom(shp_sub, bd_sub, zoom_path,
                                           (zoom_center['lon'], zoom_center['lat']))
            print('[out] %s  (shp=%d b3dm=%d)' % (zoom_path, ns, nb))
            reg['zoom'] = {'center': [zoom_center['lon'], zoom_center['lat']],
                           'shp': ns, 'b3dm': nb, 'path': zoom_path}
        reg['sampled_shp_in_overview'] = len(shp_sample)
    except Exception as e:
        reg = {'error': str(e)}

    # ---- 单栋样本 ----
    sample = buildings[0]
    if args.sample_objectid:
        for b in buildings:
            if b['objectid'] == args.sample_objectid:
                sample = b
                break
    with open(os.path.join(args.out, 'single_sample.json'), 'w', encoding='utf-8') as f:
        json.dump(sample, f, ensure_ascii=False, indent=2)
    svg_single(sample, os.path.join(args.out, 'single_sample.svg'))

    # ---- 统计 ----
    hs = sorted(b['h'] for b in buildings)
    ar = sorted(b['area_m2'] for b in buildings)
    stats = {
        'count': len(buildings),
        'height_min_med_max': [hs[0], round(hs[len(hs) // 2], 2), hs[-1]],
        'area_min_med_max_m2': [round(ar[0], 2), round(ar[len(ar) // 2], 2), round(ar[-1], 2)],
        'ring_pts_distribution': dict(sorted(
            __import__('collections').Counter(b['ring_pts'] for b in buildings).items())),
        'multipart_count': sum(1 for b in buildings if b['rings'] > 1),
        'lon_range': [min(b['lon'] for b in buildings), max(b['lon'] for b in buildings)],
        'lat_range': [min(b['lat'] for b in buildings), max(b['lat'] for b in buildings)],
        'ue_x_range': [min(b['ue_x'] for b in buildings), max(b['ue_x'] for b in buildings)],
        'ue_y_range': [min(b['ue_y'] for b in buildings), max(b['ue_y'] for b in buildings)],
    }

    report = {
        'verification': {
            'anchor_regression': anchor,
            'ue_coord_roundtrip': roundtrip,
            'csv_parse': csv_check,
            'registration': reg,
        },
        'stats': stats,
        'outputs': {
            'catalog_json': cat_path,
            'pcg_csv': csv_path,
            'footprints_csv': fp_path,
            'single_sample_json': os.path.join(args.out, 'single_sample.json'),
            'single_sample_svg': os.path.join(args.out, 'single_sample.svg'),
            'registration_svg': os.path.join(args.out, 'registration.svg'),
            'rowstruct_header': rowstruct_path,
        },
        'pcg_csv_note': ('UE 的 CSVImportFactory 需要 RowStruct；配套 USTRUCT 见同目录 '
                         'PCGBuildingRow.h.txt（首列 Name 自动作 RowName）。导入成 UDataTable 后，'
                         'PCG 的 LoadDataTable 节点按 AttributeMapping 逐行产出 UPCGPointData'
                         '（每行一个点，字段成为同名 Attribute）；再用 Make Vector 把 '
                         'UE_X/UE_Y/UE_Z 写到 $Position，YawDeg 写 Rotator，'
                         'W_m/D_m/H_m 作 Bounds/Scale，接 StaticMeshSpawner。'),
    }
    rp = os.path.join(args.out, 'verify_report.json')
    with open(rp, 'w', encoding='utf-8') as f:
        json.dump(report, f, ensure_ascii=False, indent=2)

    print('\n===== 验证结果 =====')
    print('锚点回归 delta(cm): %s' % anchor['delta_cm'])
    print('UE 往返误差: max=%.6fm mean=%.6fm' % (roundtrip['max_error_m'], roundtrip['mean_error_m']))
    print('CSV: rows=%d numeric_ok=%d finite=%s unique=%s' % (
        csv_check['rows'], csv_check['numeric_rows_ok'],
        csv_check['all_finite'], csv_check['unique_names']))
    if reg and 'nearest_neighbor' in reg and reg['nearest_neighbor']:
        print('配准: shp=%d b3dm=%d 最近邻中位=%.2fm' % (
            reg['shp_in_overlap'], reg['b3dm_in_overlap'],
            reg['nearest_neighbor']['median_m']))
    print('height min/med/max = %s' % stats['height_min_med_max'])
    print('report: %s' % rp)
    return 0


if __name__ == '__main__':
    sys.exit(main())
