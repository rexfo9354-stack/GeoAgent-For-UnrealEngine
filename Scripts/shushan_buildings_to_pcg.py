# -*- coding: utf-8 -*-
"""Turn 蜀山区_建筑_百度.shp into PCG instance points in the Cesium local frame.

Cesium georeference at Dashu Mountain uses East, South, Up, in centimeters.
Each record is one oriented box: center, yaw quaternion, and scale for the
engine 100 cm cube. Height comes from the shapefile. Ground height is sampled
from the Terrarium tiles already cached for the Hefei white model.
"""
import math
import os
import struct

import numpy as np
import shapefile
from PIL import Image

SHP = r"E:\_UE5课件\地理空间数字云poi86.com\蜀山区shp\蜀山区_建筑_百度.shp"
DEM_DIR = r"E:\GBA\dem"
OUT = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\buildings_points.bin"

ORIGIN_LON = 117.17079
ORIGIN_LAT = 31.84059
ORIGIN_H = 284.0
A = 6378137.0
F = 1.0 / 298.257223563
E2 = F * (2.0 - F)
MIN_AREA_M2 = 8.0
MIN_EDGE_M = 2.0


def lla_to_ecef(lon, lat, h):
    lon_r = math.radians(lon)
    lat_r = math.radians(lat)
    sl, cl = math.sin(lat_r), math.cos(lat_r)
    so, co = math.sin(lon_r), math.cos(lon_r)
    n = A / math.sqrt(1.0 - E2 * sl * sl)
    return (
        (n + h) * cl * co,
        (n + h) * cl * so,
        (n * (1.0 - E2) + h) * sl,
    )


_OX, _OY, _OZ = lla_to_ecef(ORIGIN_LON, ORIGIN_LAT, ORIGIN_H)
_SL0 = math.sin(math.radians(ORIGIN_LON))
_CL0 = math.cos(math.radians(ORIGIN_LON))
_SB0 = math.sin(math.radians(ORIGIN_LAT))
_CB0 = math.cos(math.radians(ORIGIN_LAT))


def lla_to_esu_cm(lon, lat, h):
    x, y, z = lla_to_ecef(lon, lat, h)
    dx, dy, dz = x - _OX, y - _OY, z - _OZ
    east = -_SL0 * dx + _CL0 * dy
    north = -_SB0 * _CL0 * dx - _SB0 * _SL0 * dy + _CB0 * dz
    up = _CB0 * _CL0 * dx + _CB0 * _SL0 * dy + _SB0 * dz
    return east * 100.0, -north * 100.0, up * 100.0


def tile_xy(lon, lat, z=11):
    n = float(1 << z)
    x = (lon + 180.0) / 360.0 * n
    lat_r = math.radians(lat)
    y = (1.0 - math.log(math.tan(lat_r) + 1.0 / math.cos(lat_r)) / math.pi) / 2.0 * n
    return x, y


class Dem:
    def __init__(self):
        self.cache = {}
        self.miss = 0
        self.hit = 0

    def sample(self, lon, lat):
        fx, fy = tile_xy(lon, lat, 11)
        tx, ty = int(math.floor(fx)), int(math.floor(fy))
        key = (tx, ty)
        img = self.cache.get(key)
        if img is None and key not in self.cache:
            path = os.path.join(DEM_DIR, "11_%d_%d.png" % (tx, ty))
            if os.path.isfile(path):
                img = np.asarray(Image.open(path).convert("RGB"))
            self.cache[key] = img
        img = self.cache[key]
        if img is None:
            self.miss += 1
            return 40.0
        self.hit += 1
        px = min(255, max(0, int((fx - tx) * 256.0)))
        py = min(255, max(0, int((fy - ty) * 256.0)))
        r, g, b = img[py, px]
        return float(r) * 256.0 + float(g) + float(b) / 256.0 - 32768.0


def exterior(shape):
    pts = shape.points
    if not pts:
        return []
    if shape.parts and len(shape.parts) > 1:
        pts = pts[shape.parts[0] : shape.parts[1]]
    if len(pts) >= 2 and pts[0] == pts[-1]:
        pts = pts[:-1]
    return pts


def main():
    reader = shapefile.Reader(SHP, encoding="utf-8")
    fields = [f[0] for f in reader.fields[1:]]
    height_index = fields.index("height")
    dem = Dem()
    records = []
    skipped = 0
    for shp, rec in zip(reader.shapes(), reader.iterRecords()):
        ring = exterior(shp)
        if len(ring) < 3:
            skipped += 1
            continue
        try:
            height_m = float(rec[height_index])
        except (TypeError, ValueError):
            skipped += 1
            continue
        if height_m < MIN_EDGE_M:
            height_m = MIN_EDGE_M
        lon = np.array([p[0] for p in ring], dtype=np.float64)
        lat = np.array([p[1] for p in ring], dtype=np.float64)
        xy = np.empty((len(ring), 2), dtype=np.float64)
        for i in range(len(ring)):
            ex, sy, _uz = lla_to_esu_cm(float(lon[i]), float(lat[i]), ORIGIN_H)
            xy[i, 0] = ex / 100.0
            xy[i, 1] = sy / 100.0
        center_xy = xy.mean(axis=0)
        delta = xy - center_xy
        cov = delta.T @ delta
        _vals, vecs = np.linalg.eigh(cov)
        axis = vecs[:, 1]
        norm = float(np.linalg.norm(axis))
        if norm < 1e-8:
            skipped += 1
            continue
        axis = axis / norm
        perp = np.array([-axis[1], axis[0]], dtype=np.float64)
        along = delta @ axis
        across = delta @ perp
        umin, umax = float(along.min()), float(along.max())
        vmin, vmax = float(across.min()), float(across.max())
        length_m = max(MIN_EDGE_M, umax - umin)
        width_m = max(MIN_EDGE_M, vmax - vmin)
        if length_m * width_m < MIN_AREA_M2:
            skipped += 1
            continue
        mid = center_xy + axis * ((umin + umax) * 0.5) + perp * ((vmin + vmax) * 0.5)
        # Inverse of the vertex conversion: recover lon/lat from the box center
        # by using the ring centroid for the ground sample. XY stays on the box.
        clon = float(lon.mean())
        clat = float(lat.mean())
        ground = dem.sample(clon, clat)
        _ex, _sy, up_cm = lla_to_esu_cm(clon, clat, ground + height_m * 0.5)
        # Place the box center in XY, and the vertical center on the ground sample.
        px = float(mid[0] * 100.0)
        py = float(mid[1] * 100.0)
        pz = float(up_cm)
        yaw = math.atan2(float(axis[1]), float(axis[0]))
        half = yaw * 0.5
        records.append(
            (
                px,
                py,
                pz,
                0.0,
                0.0,
                math.sin(half),
                math.cos(half),
                length_m,
                width_m,
                height_m,
            )
        )
    reader.close()

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "wb") as handle:
        handle.write(struct.pack("<4sII", b"SHPC", 1, len(records)))
        for row in records:
            handle.write(struct.pack("<10f", *row))

    arr = np.asarray(records, dtype=np.float64) if records else np.zeros((0, 10))
    print("count", len(records), "skipped", skipped)
    print("dem_hit", dem.hit, "dem_miss", dem.miss, "tiles", len(dem.cache))
    if len(arr):
        print(
            "xy_m",
            arr[:, 0].min() / 100.0,
            arr[:, 1].min() / 100.0,
            arr[:, 0].max() / 100.0,
            arr[:, 1].max() / 100.0,
        )
        print("z_m", arr[:, 2].min() / 100.0, arr[:, 2].max() / 100.0)
        print(
            "size_m",
            arr[:, 7].min(),
            np.median(arr[:, 7]),
            arr[:, 8].min(),
            np.median(arr[:, 8]),
            arr[:, 9].min(),
            np.median(arr[:, 9]),
            arr[:, 9].max(),
        )
    print("bytes", os.path.getsize(OUT))
    print("out", OUT)


if __name__ == "__main__":
    main()
