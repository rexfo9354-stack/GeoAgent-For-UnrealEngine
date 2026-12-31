# -*- coding: utf-8 -*-
"""Sample roof color for the buildings inside the aerial GeoTIFF.

Writes a feature table beside the city data. Does not edit
buildings_points.bin, the city DataTable, or the chunk PCG graph.
"""
import csv
import math
import os

import numpy as np
import shapefile
from PIL import Image, ImageDraw

TIF = r"D:\地图.tif"
SHP = r"E:\_UE5课件\地理空间数字云poi86.com\蜀山区shp\蜀山区_建筑_百度.shp"
OUT_CSV = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\aerial_building_features.csv"
OUT_IMG = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\aerial_roof_colors.jpg"

TIE_X = 13045222.023612456
TIE_Y = 3745014.1366126356
PIXEL_M = 0.2985821417389814
MERC = 20037508.342789244
INSET = 0.72
MIN_PIXELS = 40
ROOF_LOW = 0.35
ROOF_HIGH = 0.55
HEIGHT_SUSPECT = 150.0

SWATCH = {
    "red": (210, 96, 48),
    "gray": (168, 168, 166),
    "dark": (55, 58, 64),
    "unknown": None,
}


def mercator(lon, lat):
    x = lon / 180.0 * MERC
    lat_r = math.radians(lat)
    y = math.log(math.tan(math.pi / 4.0 + lat_r / 2.0)) / math.pi * MERC
    return x, y


def to_pixel(lon, lat):
    x, y = mercator(lon, lat)
    return (x - TIE_X) / PIXEL_M, (TIE_Y - y) / PIXEL_M


def exterior(shape):
    pts = shape.points
    if not pts:
        return []
    if shape.parts and len(shape.parts) > 1:
        pts = pts[shape.parts[0] : shape.parts[1]]
    if len(pts) >= 2 and pts[0] == pts[-1]:
        pts = pts[:-1]
    return pts


def inset_ring(pixels):
    arr = np.asarray(pixels, dtype=np.float64)
    center = arr.mean(axis=0)
    return center + INSET * (arr - center)


def inside_mask(ring, pixels):
    x = pixels[:, 0]
    y = pixels[:, 1]
    inside = np.zeros(x.shape, dtype=bool)
    n = len(ring)
    for i in range(n):
        x1, y1 = ring[i]
        x2, y2 = ring[(i + 1) % n]
        cross = ((y1 > y) != (y2 > y)) & (x < (x2 - x1) * (y - y1) / (y2 - y1 + 1e-12) + x1)
        inside ^= cross
    return inside


def classify(rgb):
    red = rgb[:, 0].astype(np.int16)
    green = rgb[:, 1].astype(np.int16)
    blue = rgb[:, 2].astype(np.int16)
    luma = (red + green + blue) / 3.0
    chroma = np.maximum(np.maximum(red, green), blue) - np.minimum(np.minimum(red, green), blue)
    kind = np.full(len(rgb), "other", dtype=object)
    tree = (green > red + 10) & (green > blue + 8) & (green > 45)
    warm = (red > 50) & (red + 6 >= green) & (red > blue + 12)
    kind[tree] = "tree"
    kind[warm & ~tree] = "red"
    kind[(luma < 42) & ~warm & ~tree] = "shadow"
    roof = kind == "other"
    kind[roof & (chroma < 30) & (luma >= 95) & (luma <= 215)] = "gray"
    kind[roof & (chroma < 34) & (luma >= 42) & (luma < 95)] = "dark"
    return kind


def sample_building(image, ring):
    shrunk = inset_ring(ring)
    min_c = max(0, int(np.floor(shrunk[:, 0].min())))
    max_c = min(image.shape[1] - 1, int(np.ceil(shrunk[:, 0].max())))
    min_r = max(0, int(np.floor(shrunk[:, 1].min())))
    max_r = min(image.shape[0] - 1, int(np.ceil(shrunk[:, 1].max())))
    if max_c <= min_c or max_r <= min_r:
        return None
    cols = np.arange(min_c, max_c + 1)
    rows = np.arange(min_r, max_r + 1)
    grid_c, grid_r = np.meshgrid(cols, rows)
    flat = np.column_stack((grid_c.ravel(), grid_r.ravel()))
    mask = inside_mask(shrunk, flat)
    if int(mask.sum()) < MIN_PIXELS:
        return None
    chosen = flat[mask].astype(np.int32)
    rgb = image[chosen[:, 1], chosen[:, 0]]
    kind = classify(rgb)
    total = len(kind)
    counts = {name: int((kind == name).sum()) for name in ("red", "gray", "dark", "tree", "shadow", "other")}
    roof_pixels = counts["red"] + counts["gray"] + counts["dark"]
    ratio = roof_pixels / float(total)
    if ratio < ROOF_LOW or roof_pixels < MIN_PIXELS:
        color = "unknown"
        confidence = "low"
    else:
        # A shaded orange roof is mostly dark pixels with a smaller warm face.
        if counts["red"] >= 0.12 * total and counts["red"] >= counts["gray"]:
            color = "red"
        else:
            color = max(("red", "gray", "dark"), key=lambda name: counts[name])
        confidence = "high" if ratio >= ROOF_HIGH else "medium"
    return {
        "pixel_count": total,
        "roof_ratio": round(ratio, 3),
        "red_ratio": round(counts["red"] / float(total), 3),
        "gray_ratio": round(counts["gray"] / float(total), 3),
        "dark_ratio": round(counts["dark"] / float(total), 3),
        "tree_ratio": round(counts["tree"] / float(total), 3),
        "shadow_ratio": round(counts["shadow"] / float(total), 3),
        "roof_color": color,
        "confidence": confidence,
    }


def main():
    image = np.asarray(Image.open(TIF).convert("RGB"))
    height, width = image.shape[:2]
    preview = Image.open(TIF).convert("RGB")
    draw = ImageDraw.Draw(preview, "RGBA")
    reader = shapefile.Reader(SHP, encoding="utf-8")
    fields = [item[0] for item in reader.fields[1:]]
    id_index = fields.index("objectid")
    gml_index = fields.index("gml_id")
    height_index = fields.index("height")
    rows = []
    for shape, rec in zip(reader.shapes(), reader.iterRecords()):
        ring = exterior(shape)
        if len(ring) < 3:
            continue
        pixels = np.array([to_pixel(lon, lat) for lon, lat in ring], dtype=np.float64)
        cx, cy = pixels.mean(axis=0)
        if not (0 <= cx < width and 0 <= cy < height):
            continue
        try:
            height_m = float(rec[height_index])
        except (TypeError, ValueError):
            height_m = 0.0
        sampled = sample_building(image, pixels)
        if sampled is None:
            sampled = {
                "pixel_count": 0,
                "roof_ratio": 0.0,
                "red_ratio": 0.0,
                "gray_ratio": 0.0,
                "dark_ratio": 0.0,
                "tree_ratio": 0.0,
                "shadow_ratio": 0.0,
                "roof_color": "unknown",
                "confidence": "low",
            }
        suspect = height_m >= HEIGHT_SUSPECT
        keep_white = sampled["confidence"] == "low" or suspect or sampled["roof_color"] == "unknown"
        floors = int(round(height_m / 3.0)) if height_m > 0 else 0
        row = {
            "objectid": rec[id_index],
            "gml_id": rec[gml_index],
            "roof_color": sampled["roof_color"],
            "confidence": sampled["confidence"],
            "keep_white": int(keep_white),
            "height_suspect": int(suspect),
            "estimated_height_m": round(height_m, 2),
            "estimated_floors": floors,
            "roof_ratio": sampled["roof_ratio"],
            "red_ratio": sampled["red_ratio"],
            "gray_ratio": sampled["gray_ratio"],
            "dark_ratio": sampled["dark_ratio"],
            "tree_ratio": sampled["tree_ratio"],
            "shadow_ratio": sampled["shadow_ratio"],
            "pixel_count": sampled["pixel_count"],
            "source_image": "地图.tif",
        }
        rows.append(row)
        outline = [(float(p[0]), float(p[1])) for p in pixels]
        swatch = SWATCH[sampled["roof_color"]]
        if keep_white or swatch is None:
            draw.line(outline + outline[:1], fill=(255, 220, 40, 255), width=2)
        else:
            draw.polygon(outline, fill=swatch + (90,), outline=swatch + (230,))
    os.makedirs(os.path.dirname(OUT_CSV), exist_ok=True)
    with open(OUT_CSV, "w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(rows[0].keys()))
        writer.writeheader()
        writer.writerows(rows)
    preview.save(OUT_IMG, quality=85)
    usable = sum(1 for row in rows if not row["keep_white"])
    print("buildings", len(rows), "colored", usable, "keep_white", len(rows) - usable)
    for color in ("red", "gray", "dark", "unknown"):
        print(color, sum(1 for row in rows if row["roof_color"] == color))


if __name__ == "__main__":
    main()
