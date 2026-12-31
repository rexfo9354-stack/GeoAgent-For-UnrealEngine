# -*- coding: utf-8 -*-
"""
P1 — Feature extraction for buildings inside D:\\地图.tif extent.

Inputs:
  - SHP building polygons (蜀山区_建筑_百度)
  - Aerial GeoTIFF (D:\\地图.tif)

Outputs (default under Data/ShushanPCG/p1p2_tif_region/):
  - features_tif_region.csv   geometric + roof assist features
  - features_tif_region.json  same rows + run metadata
  - preview_tif_region.jpg    footprint overlay colored by roof_color

Does NOT touch UE Content / PCG graphs / CesiumBuildingGenerator C++.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
import os
import sys
from typing import Dict, List, Optional

import numpy as np
import shapefile
from PIL import Image, ImageDraw

from cbg_geo import (
    GROUND_ALT,
    ORIGIN_H,
    ORIGIN_LAT,
    ORIGIN_LON,
    SHP_DEFAULT,
    TIF_DEFAULT,
    TIF_PIXEL_M,
    TIF_TIE_X,
    TIF_TIE_Y,
    ecef_of,
    enu_basis,
    exterior_ring,
    geometric_features,
    lonlat_to_tif_pixel,
    point_in_tif,
)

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


def inset_ring(pixels: np.ndarray) -> np.ndarray:
    center = pixels.mean(axis=0)
    return center + INSET * (pixels - center)


def inside_mask(ring: np.ndarray, pixels: np.ndarray) -> np.ndarray:
    x = pixels[:, 0]
    y = pixels[:, 1]
    inside = np.zeros(x.shape, dtype=bool)
    n = len(ring)
    for i in range(n):
        x1, y1 = ring[i]
        x2, y2 = ring[(i + 1) % n]
        cross = ((y1 > y) != (y2 > y)) & (
            x < (x2 - x1) * (y - y1) / (y2 - y1 + 1e-12) + x1
        )
        inside ^= cross
    return inside


def classify(rgb: np.ndarray) -> np.ndarray:
    red = rgb[:, 0].astype(np.int16)
    green = rgb[:, 1].astype(np.int16)
    blue = rgb[:, 2].astype(np.int16)
    luma = (red + green + blue) / 3.0
    chroma = np.maximum(np.maximum(red, green), blue) - np.minimum(
        np.minimum(red, green), blue
    )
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


def sample_roof(image: np.ndarray, ring_px: np.ndarray) -> Dict:
    empty = {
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
    if len(ring_px) < 3:
        return empty
    shrunk = inset_ring(ring_px)
    min_c = max(0, int(np.floor(shrunk[:, 0].min())))
    max_c = min(image.shape[1] - 1, int(np.ceil(shrunk[:, 0].max())))
    min_r = max(0, int(np.floor(shrunk[:, 1].min())))
    max_r = min(image.shape[0] - 1, int(np.ceil(shrunk[:, 1].max())))
    if max_c <= min_c or max_r <= min_r:
        return empty
    cols = np.arange(min_c, max_c + 1)
    rows = np.arange(min_r, max_r + 1)
    grid_c, grid_r = np.meshgrid(cols, rows)
    flat = np.column_stack((grid_c.ravel(), grid_r.ravel()))
    mask = inside_mask(shrunk, flat)
    if int(mask.sum()) < MIN_PIXELS:
        return empty
    chosen = flat[mask].astype(np.int32)
    rgb = image[chosen[:, 1], chosen[:, 0]]
    kind = classify(rgb)
    total = len(kind)
    counts = {
        name: int((kind == name).sum())
        for name in ("red", "gray", "dark", "tree", "shadow", "other")
    }
    roof_pixels = counts["red"] + counts["gray"] + counts["dark"]
    ratio = roof_pixels / float(total)
    if ratio < ROOF_LOW or roof_pixels < MIN_PIXELS:
        color = "unknown"
        confidence = "low"
    else:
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


def guess_roof_type(roof: Dict, geo: Dict) -> str:
    """Cheap heuristic; not a ML classifier."""
    if roof["confidence"] == "low" or roof["roof_color"] == "unknown":
        return "unknown"
    if geo["aspect_ratio"] >= 2.2 and roof["dark_ratio"] >= 0.25:
        return "gable_suspect"
    if roof["roof_color"] == "red":
        return "pitched_warm"
    if roof["roof_color"] in ("gray", "dark") and geo["rectangularity"] >= 0.75:
        return "flat_suspect"
    return "other"


def extract(args) -> Dict:
    if not os.path.isfile(args.tif):
        raise FileNotFoundError("TIF not found: %s" % args.tif)
    if not os.path.isfile(args.shp) and not os.path.isfile(args.shp + ".shp"):
        raise FileNotFoundError("SHP not found: %s" % args.shp)

    os.makedirs(args.out, exist_ok=True)
    image = np.asarray(Image.open(args.tif).convert("RGB"))
    height_px, width_px = image.shape[:2]
    preview = Image.open(args.tif).convert("RGB")
    draw = ImageDraw.Draw(preview, "RGBA")

    origin_ecef = ecef_of(args.origin_lon, args.origin_lat, args.origin_h)
    basis = enu_basis(args.origin_lon, args.origin_lat)

    reader = shapefile.Reader(args.shp, encoding="utf-8")
    fields = [item[0] for item in reader.fields[1:]]
    idx = {name: i for i, name in enumerate(fields)}
    rows: List[Dict] = []

    for shape, rec in zip(reader.shapes(), reader.iterRecords()):
        ring = exterior_ring(shape)
        if len(ring) < 3:
            continue
        pixels = np.array(
            [lonlat_to_tif_pixel(lon, lat, args.tie_x, args.tie_y, args.pixel_m) for lon, lat in ring],
            dtype=np.float64,
        )
        cx, cy = pixels.mean(axis=0)
        if not point_in_tif(cx, cy, width_px, height_px):
            continue

        try:
            height_m = float(rec[idx["height"]]) if "height" in idx else 0.0
        except (TypeError, ValueError):
            height_m = 0.0
        if height_m <= 0:
            height_m = 3.0

        oid = rec[idx["objectid"]] if "objectid" in idx else len(rows)
        try:
            oid = int(oid)
        except (TypeError, ValueError):
            oid = len(rows)
        gml = str(rec[idx["gml_id"]]) if "gml_id" in idx else ""

        geo = geometric_features(ring, height_m, origin_ecef, basis)
        roof = sample_roof(image, pixels)
        suspect = height_m >= HEIGHT_SUSPECT
        keep_white = (
            roof["confidence"] == "low"
            or suspect
            or roof["roof_color"] == "unknown"
        )
        roof_type = guess_roof_type(roof, geo)
        ring_pts_norm = min(geo["ring_pts"] / 32.0, 2.0)

        row = {
            "objectid": oid,
            "gml_id": gml,
            "in_tif": 1,
            "source_image": os.path.basename(args.tif),
            # geometry
            **geo,
            "ring_pts_norm": round(ring_pts_norm, 4),
            # roof assist
            **roof,
            "roof_type": roof_type,
            "keep_white": int(keep_white),
            "height_suspect": int(suspect),
            "px_cx": round(float(cx), 2),
            "px_cy": round(float(cy), 2),
        }
        rows.append(row)

        outline = [(float(p[0]), float(p[1])) for p in pixels]
        swatch = SWATCH.get(roof["roof_color"])
        if keep_white or swatch is None:
            draw.line(outline + outline[:1], fill=(255, 220, 40, 255), width=2)
        else:
            draw.polygon(outline, fill=swatch + (90,), outline=swatch + (230,))

    reader.close()

    csv_path = os.path.join(args.out, "features_tif_region.csv")
    json_path = os.path.join(args.out, "features_tif_region.json")
    jpg_path = os.path.join(args.out, "preview_tif_region.jpg")

    if not rows:
        raise RuntimeError("No buildings found inside TIF extent")

    fieldnames = list(rows[0].keys())
    with open(csv_path, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames)
        w.writeheader()
        w.writerows(rows)

    meta = {
        "phase": "P1",
        "scope": "buildings whose footprint centroid falls inside D:\\地图.tif",
        "tif": args.tif,
        "shp": args.shp,
        "tif_size_px": [width_px, height_px],
        "count": len(rows),
        "roof_color_hist": {
            c: sum(1 for r in rows if r["roof_color"] == c)
            for c in ("red", "gray", "dark", "unknown")
        },
        "georef": {
            "tie_x": args.tie_x,
            "tie_y": args.tie_y,
            "pixel_m": args.pixel_m,
            "origin_lon": args.origin_lon,
            "origin_lat": args.origin_lat,
            "origin_h": args.origin_h,
            "ground_alt": GROUND_ALT,
        },
        "outputs": {"csv": csv_path, "json": json_path, "preview": jpg_path},
        "buildings": rows,
    }
    with open(json_path, "w", encoding="utf-8") as f:
        json.dump(meta, f, ensure_ascii=False, indent=2)

    preview.save(jpg_path, quality=85)
    print("[P1] buildings_in_tif=%d" % len(rows))
    print("[P1] roof:", meta["roof_color_hist"])
    print("[P1] csv:", csv_path)
    print("[P1] preview:", jpg_path)
    return meta


def build_argparser():
    ap = argparse.ArgumentParser(description="P1 feature extract for TIF-region buildings")
    ap.add_argument("--tif", default=TIF_DEFAULT)
    ap.add_argument("--shp", default=SHP_DEFAULT)
    ap.add_argument(
        "--out",
        default=r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\p1p2_tif_region",
    )
    ap.add_argument("--origin-lon", type=float, default=ORIGIN_LON)
    ap.add_argument("--origin-lat", type=float, default=ORIGIN_LAT)
    ap.add_argument("--origin-h", type=float, default=ORIGIN_H)
    ap.add_argument("--tie-x", type=float, default=TIF_TIE_X)
    ap.add_argument("--tie-y", type=float, default=TIF_TIE_Y)
    ap.add_argument("--pixel-m", type=float, default=TIF_PIXEL_M)
    return ap


def main(argv=None):
    args = build_argparser().parse_args(argv)
    extract(args)
    return 0


if __name__ == "__main__":
    sys.exit(main())