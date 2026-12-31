# -*- coding: utf-8 -*-
"""
Extract SHP buildings whose footprint centroid falls inside D:\\地图.tif,
and write a UE-ready CSV (world cm + OBB) for CesiumBuildingGenerator preview.

Source geometry: 蜀山区_建筑_百度.shp
Filter: TIF pixel extent (same georef as extract_aerial_roof_features.py)
Pose: Cesium East/South/Up cm (same as shp_to_pcg_catalog.py)

Optionally joins template_id from buildings_with_template.csv when present.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
import os
import sys

import shapefile
from PIL import Image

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
    llh_to_enu,
    point_in_tif,
)

# Re-export helper used only here
def llh_to_ue_cm(lon, lat, alt_m, origin_ecef, basis):
    E, N, U = llh_to_enu(lon, lat, alt_m, origin_ecef, basis)
    return E * 100.0, -N * 100.0, U * 100.0


def load_template_map(path: str) -> dict:
    if not path or not os.path.isfile(path):
        return {}
    out = {}
    with open(path, "r", encoding="utf-8", newline="") as f:
        for row in csv.DictReader(f):
            try:
                oid = int(row["objectid"])
            except (KeyError, TypeError, ValueError):
                continue
            out[oid] = {
                "template_id": row.get("template_id", ""),
                "cluster_index": row.get("cluster_index", "-1"),
                "roof_color": row.get("roof_color", ""),
            }
    return out


def extract(args):
    if not os.path.isfile(args.tif):
        raise FileNotFoundError(args.tif)
    shp_path = args.shp
    if not os.path.isfile(shp_path) and os.path.isfile(shp_path + ".shp"):
        shp_path = shp_path + ".shp"
    if not os.path.isfile(shp_path):
        raise FileNotFoundError(args.shp)

    os.makedirs(args.out, exist_ok=True)
    img = Image.open(args.tif)
    width_px, height_px = img.size

    origin_ecef = ecef_of(args.origin_lon, args.origin_lat, args.origin_h)
    basis = enu_basis(args.origin_lon, args.origin_lat)
    templates = load_template_map(args.templates)

    reader = shapefile.Reader(args.shp, encoding="utf-8")
    fields = [f[0] for f in reader.fields[1:]]
    idx = {n: i for i, n in enumerate(fields)}

    rows = []
    for shape, rec in zip(reader.shapes(), reader.iterRecords()):
        ring = exterior_ring(shape)
        if len(ring) < 3:
            continue
        pixels = [lonlat_to_tif_pixel(lon, lat, args.tie_x, args.tie_y, args.pixel_m) for lon, lat in ring]
        cx = sum(p[0] for p in pixels) / len(pixels)
        cy = sum(p[1] for p in pixels) / len(pixels)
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
        center_alt = args.ground_alt + geo["h_m"] * 0.5
        ue_x, ue_y, ue_z = llh_to_ue_cm(
            geo["obb_lon"], geo["obb_lat"], center_alt, origin_ecef, basis
        )
        ue_yaw = -geo["yaw_deg"]

        tmpl = templates.get(oid, {})
        rows.append(
            {
                "Name": "OID_%d" % oid,
                "ObjectId": oid,
                "GmlId": gml,
                "UE_X": round(ue_x, 2),
                "UE_Y": round(ue_y, 2),
                "UE_Z": round(ue_z, 2),
                "YawDeg": round(ue_yaw, 3),
                "W_m": geo["w_m"],
                "D_m": geo["d_m"],
                "H_m": geo["h_m"],
                "Floors": geo["floors_est"],
                "Area_m2": geo["area_m2"],
                "Lon": geo["obb_lon"],
                "Lat": geo["obb_lat"],
                "CentroidLon": geo["centroid_lon"],
                "CentroidLat": geo["centroid_lat"],
                "Alt": round(args.ground_alt, 3),
                "YawEnuDeg": geo["yaw_deg"],
                "RingPts": geo["ring_pts"],
                "TemplateId": tmpl.get("template_id", ""),
                "ClusterIndex": tmpl.get("cluster_index", ""),
                "RoofColor": tmpl.get("roof_color", ""),
                "InTif": 1,
                "SourceImage": os.path.basename(args.tif),
                # aliases for CBG loader compatibility
                "objectid": oid,
                "gml_id": gml,
                "w_m": geo["w_m"],
                "d_m": geo["d_m"],
                "h_m": geo["h_m"],
                "obb_lon": geo["obb_lon"],
                "obb_lat": geo["obb_lat"],
                "yaw_deg": geo["yaw_deg"],
                "floors_est": geo["floors_est"],
                "template_id": tmpl.get("template_id", ""),
                "cluster_index": tmpl.get("cluster_index", "-1"),
                "keep_white": 0,
            }
        )

    reader.close()
    if not rows:
        raise RuntimeError("No SHP buildings found inside TIF extent")

    csv_path = os.path.join(args.out, "tif_region_buildings_ue.csv")
    json_path = os.path.join(args.out, "tif_region_buildings_ue.json")
    fieldnames = list(rows[0].keys())
    with open(csv_path, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames)
        w.writeheader()
        w.writerows(rows)

    meta = {
        "count": len(rows),
        "tif": args.tif,
        "shp": args.shp,
        "tif_size_px": [width_px, height_px],
        "georef_origin": {
            "lon": args.origin_lon,
            "lat": args.origin_lat,
            "h": args.origin_h,
            "ground_alt": args.ground_alt,
        },
        "csv": csv_path,
        "note": "SHP ∩ TIF only. UE_X/Y/Z are cm (East/South/Up). Use CBG Shift+4 → 加载TIF区建筑.",
    }
    with open(json_path, "w", encoding="utf-8") as f:
        json.dump(meta, f, ensure_ascii=False, indent=2)

    print("[extract] buildings=%d" % len(rows))
    print("[extract] csv=%s" % csv_path)
    print("[extract] json=%s" % json_path)
    return meta


def main():
    ap = argparse.ArgumentParser(description="Extract SHP buildings in TIF region → UE CSV")
    ap.add_argument("--tif", default=TIF_DEFAULT)
    ap.add_argument("--shp", default=SHP_DEFAULT)
    ap.add_argument(
        "--out",
        default=r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\p1p2_tif_region",
    )
    ap.add_argument(
        "--templates",
        default=r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\p1p2_tif_region\buildings_with_template.csv",
        help="Optional P2 CSV to join TemplateId",
    )
    ap.add_argument("--origin-lon", type=float, default=ORIGIN_LON)
    ap.add_argument("--origin-lat", type=float, default=ORIGIN_LAT)
    ap.add_argument("--origin-h", type=float, default=ORIGIN_H)
    ap.add_argument("--ground-alt", type=float, default=GROUND_ALT)
    ap.add_argument("--tie-x", type=float, default=TIF_TIE_X)
    ap.add_argument("--tie-y", type=float, default=TIF_TIE_Y)
    ap.add_argument("--pixel-m", type=float, default=TIF_PIXEL_M)
    args = ap.parse_args()
    extract(args)
    return 0


if __name__ == "__main__":
    sys.exit(main())