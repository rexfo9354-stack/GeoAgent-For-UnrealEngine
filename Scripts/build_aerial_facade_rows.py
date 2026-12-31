# -*- coding: utf-8 -*-
"""Window, sill and floor-line parts for the aerial buildings that already have roofs.

The white box stays the wall. These parts sit a few centimeters outside it.
Duplicate shapefile records are skipped, same as the roof table.
"""
import csv
import importlib.util
import os

import numpy as np

OUT_CSV = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\aerial_facade_rows.csv"
ROOF_SCRIPT = r"D:\UrealEngie\gameBaseFatapro\Scripts\build_aerial_roof_rows.py"
GLASS, METAL, STONE, ACCENT = 2, 3, 4, 5
COLUMNS = (
    "Name", "Transform", "Density", "BoundsMin", "BoundsMax", "Color", "Steepness", "Seed", "MetadataEntry",
)


def _load_roof():
    spec = importlib.util.spec_from_file_location("build_aerial_roof_rows", ROOF_SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class _Skin(object):
    def __init__(self, roof, name, quat, px, py, pz, sx, sy, sz):
        self.roof = roof
        self.name = name
        self.quat = quat
        self.px = px
        self.py = py
        self.pz = pz
        self.sx = sx
        self.sy = sy
        self.sz = sz
        self.parts = []

    def add(self, local, scale, kind):
        world = self.roof._qrot(self.quat, local)
        loc = (self.px + world[0], self.py + world[1], self.pz + world[2])
        self.parts.append((
            "%s_%d" % (self.name, len(self.parts) + 1),
            self.roof._xform(self.quat, loc, scale),
            kind,
        ))

    def _bays(self, length_m):
        count = int(round(length_m / 4.2))
        return max(1, min(5, count))

    def _along(self, length_m, index, count):
        half = length_m * 50.0
        margin = min(80.0, half * 0.25)
        if count == 1:
            return 0.0
        span = half * 2.0 - margin * 2.0
        return -half + margin + span * (index + 0.5) / count

    def band(self, z_cm, thick, kind, proud):
        hx = self.sx * 50.0
        hy = self.sy * 50.0
        self.add((0.0, hy + proud, z_cm), (self.sx + 0.35, 0.16, thick), kind)
        self.add((0.0, -(hy + proud), z_cm), (self.sx + 0.35, 0.16, thick), kind)
        self.add((hx + proud, 0.0, z_cm), (0.16, self.sy + 0.35, thick), kind)
        self.add((-(hx + proud), 0.0, z_cm), (0.16, self.sy + 0.35, thick), kind)

    def corners(self):
        hx = self.sx * 50.0 + 10.0
        hy = self.sy * 50.0 + 10.0
        for sx in (-1.0, 1.0):
            for sy in (-1.0, 1.0):
                self.add((sx * hx, sy * hy, 0.0), (0.28, 0.28, self.sz), STONE)

    def windows(self, floor_m, win_h):
        floors = max(1, min(12, int(round(self.sz / floor_m))))
        base = -self.sz * 50.0
        top = self.sz * 50.0 - 30.0
        for level in range(floors):
            z0 = base + level * floor_m * 100.0
            z1 = min(top, z0 + floor_m * 100.0)
            if z1 - z0 < 120.0:
                continue
            center = (z0 + z1) * 0.5 + 15.0
            self._openings(center, win_h)
            self.band(z0 + 8.0, 0.12, ACCENT, 6.0)
        self.band(base + 40.0, 0.7, STONE, 8.0)

    def _openings(self, z_cm, win_h):
        self._row(True, self.sx, self.sy, z_cm, win_h)
        self._row(False, self.sy, self.sx, z_cm, win_h)

    def _row(self, along_x, length_m, depth_m, z_cm, win_h):
        if length_m < 5.0:
            return
        count = self._bays(length_m)
        win_w = min(2.4, max(1.1, length_m / count - 0.9))
        half = depth_m * 50.0
        for index in range(count):
            along = self._along(length_m, index, count)
            for sign in (-1.0, 1.0):
                if along_x:
                    glass = (along, sign * (half + 16.0), z_cm)
                    glass_scale = (win_w, 0.05, win_h)
                    sill = (along, sign * (half + 24.0), z_cm - win_h * 50.0 - 6.0)
                    sill_scale = (win_w + 0.18, 0.14, 0.08)
                else:
                    glass = (sign * (half + 16.0), along, z_cm)
                    glass_scale = (0.05, win_w, win_h)
                    sill = (sign * (half + 24.0), along, z_cm - win_h * 50.0 - 6.0)
                    sill_scale = (0.14, win_w + 0.18, 0.08)
                self.add(glass, glass_scale, GLASS)
                self.add(sill, sill_scale, STONE)

    def shop(self):
        self.windows(3.2, 1.35)
        half = self.sy * 50.0
        if self.sx >= 8.0 and self.sz >= 5.0:
            z = -self.sz * 50.0 + 160.0
            self.add((0.0, half + 20.0, z), (self.sx * 0.72, 0.06, 2.2), GLASS)
            self.add((0.0, -(half + 20.0), z), (self.sx * 0.72, 0.06, 2.2), GLASS)

    def curtain(self):
        inset_z0 = -self.sz * 50.0 + 180.0
        inset_z1 = self.sz * 50.0 - 160.0
        if inset_z1 <= inset_z0 + 200.0:
            self.windows(4.0, 1.8)
            return
        center = (inset_z0 + inset_z1) * 0.5
        height_m = (inset_z1 - inset_z0) / 100.0
        hx = self.sx * 50.0
        hy = self.sy * 50.0
        self.add((0.0, hy + 14.0, center), (max(2.0, self.sx * 0.82), 0.05, height_m), GLASS)
        self.add((0.0, -(hy + 14.0), center), (max(2.0, self.sx * 0.82), 0.05, height_m), GLASS)
        self.add((hx + 14.0, 0.0, center), (0.05, max(2.0, self.sy * 0.82), height_m), GLASS)
        self.add((-(hx + 14.0), 0.0, center), (0.05, max(2.0, self.sy * 0.82), height_m), GLASS)
        step = 400.0
        z = inset_z0
        while z < inset_z1:
            self.band(z, 0.16, METAL, 18.0)
            z += step
        self.band(-self.sz * 50.0 + 70.0, 1.1, STONE, 10.0)
        self.corners()


def _style(feature, height_m, gable):
    if height_m > 48.0:
        return "curtain"
    if gable:
        return "house"
    if height_m <= 14.0:
        return "shop"
    return "house"


def main():
    roof = _load_roof()
    wanted = {}
    with open(roof.FEATURE_CSV, encoding="utf-8", newline="") as handle:
        for row in csv.DictReader(handle):
            if row["keep_white"] != "0" or row.get("roof_type") == "duplicate":
                continue
            if row["roof_color"] not in roof.COLOR_SEED:
                continue
            wanted[str(row["objectid"])] = row
    module = roof._load_converter()
    reader = module.shapefile.Reader(module.SHP, encoding="utf-8")
    fields = [item[0] for item in reader.fields[1:]]
    id_index = fields.index("objectid")
    height_index = fields.index("height")
    dem = module.Dem()
    points, grid = roof._load_bin()
    rows = []
    used = set()
    counts = {"house": 0, "shop": 0, "curtain": 0}
    for shape, rec in zip(reader.shapes(), reader.iterRecords()):
        key = str(rec[id_index])
        feature = wanted.get(key)
        if feature is None:
            continue
        ring = module.exterior(shape)
        height_m = float(rec[height_index])
        box = roof._box(module, ring, height_m, dem)
        nearest, dist, hit = roof._nearest(points, grid, box[0], box[1])
        if nearest is None or dist > 300.0 or hit in used:
            continue
        used.add(hit)
        px, py, pz = float(nearest[0]), float(nearest[1]), float(nearest[2])
        quat = (float(nearest[3]), float(nearest[4]), float(nearest[5]), float(nearest[6]))
        sx, sy, sz = float(nearest[7]), float(nearest[8]), float(nearest[9])
        if min(sx, sy) < 4.0 or sz < 4.0:
            continue
        xy = np.empty((len(ring), 2), dtype=np.float64)
        for index, (lon, lat) in enumerate(ring):
            ex, south, _uz = module.lla_to_esu_cm(float(lon), float(lat), module.ORIGIN_H)
            xy[index, 0] = ex / 100.0
            xy[index, 1] = south / 100.0
        length_m = max(sx, sy)
        span_m = min(sx, sy)
        fill = roof._shoelace(xy) / max(length_m * span_m, 1.0)
        gable = roof._is_gable(feature, span_m, sz, fill)
        kind = _style(feature, sz, gable)
        skin = _Skin(roof, "face_%s" % key, quat, px, py, pz, sx, sy, sz)
        if kind == "curtain":
            skin.curtain()
        elif kind == "shop":
            skin.shop()
            skin.corners()
        else:
            skin.windows(3.0, 1.45)
            skin.corners()
        rows.extend(skin.parts)
        counts[kind] += 1
    reader.close()
    os.makedirs(os.path.dirname(OUT_CSV), exist_ok=True)
    with open(OUT_CSV, "w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(COLUMNS)
        for name, transform, seed in rows:
            writer.writerow((
                name,
                transform,
                "1.0",
                "(X=-1.000000,Y=-1.000000,Z=-1.000000)",
                "(X=1.000000,Y=1.000000,Z=1.000000)",
                "(X=1.000000,Y=1.000000,Z=1.000000,W=1.000000)",
                "0.5",
                str(int(seed)),
                "-1",
            ))
    print(
        "buildings", sum(counts.values()),
        "house", counts["house"],
        "shop", counts["shop"],
        "curtain", counts["curtain"],
        "parts", len(rows),
    )


if __name__ == "__main__":
    main()
