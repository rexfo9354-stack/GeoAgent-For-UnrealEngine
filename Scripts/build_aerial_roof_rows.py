# -*- coding: utf-8 -*-
"""Build PCG rows for the 122 colored flat roofs inside the aerial.

The box uses the same center, yaw, and scale as the city points, so a later
step can remove those city instances instead of stacking a second building.
"""
import csv
import importlib.util
import math
import os
import struct
from collections import defaultdict

import numpy as np
from PIL import Image, ImageDraw

FEATURE_CSV = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\aerial_building_features.csv"
BIN_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\buildings_points.bin"
OUT_CSV = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\aerial_roof_rows.csv"
PREVIEW = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\aerial_roof_forms.jpg"
GABLE_DEG = 28.0
GABLE_MAX_SPAN_M = 30.0
GABLE_MAX_HEIGHT_M = 40.0
CONVERTER = r"D:\UrealEngie\gameBaseFatapro\Scripts\shushan_buildings_to_pcg.py"

COLUMNS = (
    "Name", "Transform", "Density", "BoundsMin", "BoundsMax", "Color", "Steepness", "Seed", "MetadataEntry",
)
COLOR_SEED = {"red": 1, "gray": 2, "dark": 3}


def _qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    )


def _qrot(q, v):
    x, y, z, w = q
    vx, vy, vz = v
    tx = 2.0 * (y * vz - z * vy)
    ty = 2.0 * (z * vx - x * vz)
    tz = 2.0 * (x * vy - y * vx)
    return (
        vx + w * tx + (y * tz - z * ty),
        vy + w * ty + (z * tx - x * tz),
        vz + w * tz + (x * ty - y * tx),
    )


def _xform(rot, loc, scale):
    return (
        "(Rotation=(X=%.7f,Y=%.7f,Z=%.7f,W=%.7f),Translation=(X=%.3f,Y=%.3f,Z=%.3f),Scale3D=(X=%.5f,Y=%.5f,Z=%.5f))"
        % (rot[0], rot[1], rot[2], rot[3], loc[0], loc[1], loc[2], scale[0], scale[1], scale[2])
    )


def _is_gable(feature, span_m, height_m, fill):
    if feature["roof_color"] != "red" or feature["confidence"] != "high":
        return False
    if span_m > GABLE_MAX_SPAN_M or height_m > GABLE_MAX_HEIGHT_M:
        return False
    # A wide footprint only gets one ridge when the polygon actually fills the box.
    if span_m > 22.0 and fill < 0.7:
        return False
    return True


def _shoelace(xy):
    x = xy[:, 0]
    y = xy[:, 1]
    return 0.5 * abs(float(np.dot(x, np.roll(y, -1)) - np.dot(y, np.roll(x, -1))))


def _gable_parts(name, quat, px, py, pz, length_m, span_m, height_m, seed, color):
    theta = math.radians(GABLE_DEG)
    eave_z = pz + height_m * 50.0
    rise = span_m * 50.0 * math.tan(theta)
    slope_len = (span_m * 0.5) / math.cos(theta)
    parts = []
    ridge_z = []
    for sign, pitch in ((1.0, -theta), (-1.0, theta)):
        local_q = (math.sin(pitch * 0.5), 0.0, 0.0, math.cos(pitch * 0.5))
        world_q = _qmul(quat, local_q)
        center = _qrot(quat, (0.0, sign * span_m * 25.0, rise * 0.5 + 12.0))
        loc = (px + center[0], py + center[1], eave_z + center[2])
        parts.append((
            "%s_%s" % (name, "p" if sign > 0 else "n"),
            _xform(world_q, loc, (length_m * 1.04, slope_len, 0.22)),
            seed,
            color,
        ))
        half = slope_len * 50.0
        inner = _qrot(world_q, (0.0, -sign * half, 0.0))
        ridge_z.append(loc[2] + inner[2])
    cap_h = max(ridge_z) + 8.0
    cap = _qrot(quat, (0.0, 0.0, 0.0))
    parts.append((
        name + "_r",
        _xform(quat, (px + cap[0], py + cap[1], cap_h), (length_m * 1.04, 0.42, 0.22)),
        seed,
        color,
    ))
    return parts, max(ridge_z) - min(ridge_z)


def _load_converter():
    spec = importlib.util.spec_from_file_location("shushan_buildings_to_pcg", CONVERTER)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def _load_bin():
    with open(BIN_PATH, "rb") as handle:
        blob = handle.read()
    magic, _version, count = struct.unpack_from("<4sII", blob)
    if magic != b"SHPC":
        raise RuntimeError("unexpected points file")
    points = np.frombuffer(blob, dtype="<f4", count=count * 10, offset=12).reshape(count, 10).astype(np.float64)
    grid = defaultdict(list)
    for index, point in enumerate(points):
        grid[(int(point[0] // 2000.0), int(point[1] // 2000.0))].append(index)
    return points, grid


def _nearest(points, grid, x, y):
    cx, cy = int(x // 2000.0), int(y // 2000.0)
    best = None
    best_i = None
    best_d = None
    for ox in (-1, 0, 1):
        for oy in (-1, 0, 1):
            for index in grid.get((cx + ox, cy + oy), ()):
                point = points[index]
                dist = (point[0] - x) ** 2 + (point[1] - y) ** 2
                if best_d is None or dist < best_d:
                    best = point
                    best_i = index
                    best_d = dist
    if best_d is None:
        return None, None, None
    return best, math.sqrt(best_d), best_i


def _box(module, ring, height_m, dem):
    lon = np.array([p[0] for p in ring], dtype=np.float64)
    lat = np.array([p[1] for p in ring], dtype=np.float64)
    xy = np.empty((len(ring), 2), dtype=np.float64)
    for i in range(len(ring)):
        ex, sy, _uz = module.lla_to_esu_cm(float(lon[i]), float(lat[i]), module.ORIGIN_H)
        xy[i, 0] = ex / 100.0
        xy[i, 1] = sy / 100.0
    center_xy = xy.mean(axis=0)
    delta = xy - center_xy
    _vals, vecs = np.linalg.eigh(delta.T @ delta)
    axis = vecs[:, 1]
    axis = axis / float(np.linalg.norm(axis))
    perp = np.array([-axis[1], axis[0]], dtype=np.float64)
    along = delta @ axis
    across = delta @ perp
    umin, umax = float(along.min()), float(along.max())
    vmin, vmax = float(across.min()), float(across.max())
    length_m = max(module.MIN_EDGE_M, umax - umin)
    width_m = max(module.MIN_EDGE_M, vmax - vmin)
    mid = center_xy + axis * ((umin + umax) * 0.5) + perp * ((vmin + vmax) * 0.5)
    ground = dem.sample(float(lon.mean()), float(lat.mean()))
    _ex, _sy, up_cm = module.lla_to_esu_cm(float(lon.mean()), float(lat.mean()), ground + height_m * 0.5)
    yaw = math.atan2(float(axis[1]), float(axis[0]))
    half = yaw * 0.5
    return (
        float(mid[0] * 100.0),
        float(mid[1] * 100.0),
        float(up_cm),
        0.0,
        0.0,
        math.sin(half),
        math.cos(half),
        length_m,
        width_m,
        height_m,
    )


def _write_forms(forms):
    with open(FEATURE_CSV, encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle)
        fieldnames = list(reader.fieldnames)
        source = list(reader)
    if "roof_type" not in fieldnames:
        fieldnames.append("roof_type")
    for row in source:
        row["roof_type"] = forms.get(str(row["objectid"]), "unknown")
    with open(FEATURE_CSV, "w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=fieldnames)
        writer.writeheader()
        writer.writerows(source)


def main():
    module = _load_converter()
    wanted = {}
    with open(FEATURE_CSV, encoding="utf-8", newline="") as handle:
        for row in csv.DictReader(handle):
            if row["keep_white"] != "0":
                continue
            if row["roof_color"] not in COLOR_SEED:
                continue
            wanted[str(row["objectid"])] = row
    reader = module.shapefile.Reader(module.SHP, encoding="utf-8")
    fields = [item[0] for item in reader.fields[1:]]
    id_index = fields.index("objectid")
    height_index = fields.index("height")
    dem = module.Dem()
    points, grid = _load_bin()
    aerial = importlib.util.spec_from_file_location(
        "extract_aerial_roof_features",
        r"D:\UrealEngie\gameBaseFatapro\Scripts\extract_aerial_roof_features.py",
    )
    aerial_mod = importlib.util.module_from_spec(aerial)
    aerial.loader.exec_module(aerial_mod)
    preview = Image.open(aerial_mod.TIF).convert("RGB")
    draw = ImageDraw.Draw(preview, "RGBA")
    rows = []
    distances = []
    forms = {}
    missing = 0
    ridge_gap = []
    used = set()
    duplicates = 0
    for shape, rec in zip(reader.shapes(), reader.iterRecords()):
        key = str(rec[id_index])
        feature = wanted.get(key)
        if feature is None:
            continue
        ring = module.exterior(shape)
        height_m = float(rec[height_index])
        box = _box(module, ring, height_m, dem)
        nearest, dist, hit = _nearest(points, grid, box[0], box[1])
        if nearest is None or dist > 300.0:
            missing += 1
            continue
        if hit in used:
            forms[key] = "duplicate"
            duplicates += 1
            del wanted[key]
            continue
        used.add(hit)
        px, py, pz = float(nearest[0]), float(nearest[1]), float(nearest[2])
        quat = (float(nearest[3]), float(nearest[4]), float(nearest[5]), float(nearest[6]))
        sx, sy, sz = float(nearest[7]), float(nearest[8]), float(nearest[9])
        span_m = min(sx, sy)
        length_m = max(sx, sy)
        seed = COLOR_SEED[feature["roof_color"]]
        outline = [aerial_mod.to_pixel(lon, lat) for lon, lat in ring]
        xy = np.empty((len(ring), 2), dtype=np.float64)
        for index, (lon, lat) in enumerate(ring):
            ex, sy_m, _uz = module.lla_to_esu_cm(float(lon), float(lat), module.ORIGIN_H)
            xy[index, 0] = ex / 100.0
            xy[index, 1] = sy_m / 100.0
        fill = _shoelace(xy) / max(length_m * span_m, 1.0)
        if _is_gable(feature, span_m, sz, fill):
            # Ridge runs along the long side of the existing box.
            roof_q = quat
            if sy > sx:
                roof_q = _qmul(quat, (0.0, 0.0, math.sin(math.pi / 4.0), math.cos(math.pi / 4.0)))
            parts, gap = _gable_parts("roof_%s" % key, roof_q, px, py, pz, length_m, span_m, sz, seed, feature["roof_color"])
            rows.extend(parts)
            ridge_gap.append(gap)
            forms[key] = "gable"
            draw.polygon(outline, fill=(220, 40, 40, 110), outline=(255, 80, 40, 255))
        else:
            thick = 0.4
            top = pz + sz * 50.0 + thick * 50.0 + 8.0
            rows.append((
                "roof_%s" % key,
                _xform(quat, (px, py, top), (sx * 1.03, sy * 1.03, thick)),
                seed,
                feature["roof_color"],
            ))
            forms[key] = "flat"
            draw.polygon(outline, fill=(70, 150, 220, 90), outline=(90, 180, 255, 255))
        distances.append(dist)
        del wanted[key]
    reader.close()
    _write_forms(forms)
    preview.save(PREVIEW, quality=85)
    os.makedirs(os.path.dirname(OUT_CSV), exist_ok=True)
    with open(OUT_CSV, "w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(COLUMNS)
        for name, transform, seed, _color in rows:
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
    distances.sort()
    print("rows", len(rows), "unmatched", missing, "leftover", len(wanted))
    if distances:
        print(
            "match_cm median %.1f p95 %.1f max %.1f"
            % (distances[len(distances) // 2], distances[int(len(distances) * 0.95)], distances[-1])
        )
    colors = {1: 0, 2: 0, 3: 0}
    for _name, _transform, seed, _color in rows:
        colors[seed] += 1
    gable_n = sum(1 for value in forms.values() if value == "gable")
    flat_n = sum(1 for value in forms.values() if value == "flat")
    print(
        "buildings gable", gable_n,
        "flat", flat_n,
        "duplicate", duplicates,
        "parts", len(rows),
    )
    print("red_parts", colors[1], "gray_parts", colors[2], "dark_parts", colors[3])
    if ridge_gap:
        ridge_gap.sort()
        print("ridge_gap_cm median %.1f max %.1f" % (ridge_gap[len(ridge_gap) // 2], ridge_gap[-1]))


if __name__ == "__main__":
    main()
