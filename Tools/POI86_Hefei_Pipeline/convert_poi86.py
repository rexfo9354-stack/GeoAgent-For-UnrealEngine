#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
POI86 (Amap / GCJ-02) -> WGS84 GeoJSON converter for Cesium for Unreal.

WHY: POI86 data is sourced from Amap, whose coordinates use GCJ-02 (Mars datum).
     Cesium / UE uses WGS84. Loading raw POI86 data produces a ~300-500 m offset.
     This script converts coordinates to WGS84 and extracts park/green features.

HOW TO USE:
  1. On https://www.poi86.com/poi/amap/city/340100.html download these layers
     in GeoJSON format (choose GeoJSON, not Shapefile - then no extra packages needed):
       道路路网 (roads), 水系水路 (waterways), 水域 (water),
       土地使用 (landuse), 建筑轮廓 (buildings)  [optional], 边界 (boundary)
  2. Copy the downloaded .geojson / .json files into ./input/
  3. Run:  python convert_poi86.py
  4. Results appear in ./output/ :
       <name>_wgs84.geojson   - converted, ready for Cesium
       parks_wgs84.geojson    - park / green features merged from all layers
  5. VERIFY OFFSET (important): in Cesium, load BOTH the original file from
     ./input/ and the converted one from ./output/ with different colors.
     The converted one should align with the base map; the original will be shifted.

OPTIONS:
  python convert_poi86.py --test     Run a coordinate-math self check.
  python convert_poi86.py --no-convert   Just extract parks, keep coords as-is.
"""

import json
import math
import os
import sys
from datetime import datetime

BASE = os.path.dirname(os.path.abspath(__file__))
INPUT_DIR = os.path.join(BASE, "input")
OUTPUT_DIR = os.path.join(BASE, "output")

PI = math.pi
A = 6378245.0
EE = 0.00669342162296594323

PARK_KEYWORDS = (
    "公园", "绿地", "绿化", "园林", "植物园", "广场", "湿地", "景区", "森林",
    "park", "garden", "green", "grass", "forest", "plaza", "wood", "zoo",
)


def out_of_china(lng, lat):
    return not (73.66 < lng < 135.05 and 3.86 < lat < 53.55)


def _transform_lat(x, y):
    ret = -100.0 + 2.0 * x + 3.0 * y + 0.2 * y * y + 0.1 * x * y + 0.2 * math.sqrt(abs(x))
    ret += (20.0 * math.sin(6.0 * x * PI) + 20.0 * math.sin(2.0 * x * PI)) * 2.0 / 3.0
    ret += (20.0 * math.sin(y * PI) + 40.0 * math.sin(y / 3.0 * PI)) * 2.0 / 3.0
    ret += (160.0 * math.sin(y / 12.0 * PI) + 320 * math.sin(y * PI / 30.0)) * 2.0 / 3.0
    return ret


def _transform_lng(x, y):
    ret = 300.0 + x + 2.0 * y + 0.1 * x * x + 0.1 * x * y + 0.1 * math.sqrt(abs(x))
    ret += (20.0 * math.sin(6.0 * x * PI) + 20.0 * math.sin(2.0 * x * PI)) * 2.0 / 3.0
    ret += (20.0 * math.sin(x * PI) + 40.0 * math.sin(x / 3.0 * PI)) * 2.0 / 3.0
    ret += (150.0 * math.sin(x / 12.0 * PI) + 300.0 * math.sin(x / 30.0 * PI)) * 2.0 / 3.0
    return ret


def wgs84_to_gcj02(lng, lat):
    if out_of_china(lng, lat):
        return lng, lat
    dlat = _transform_lat(lng - 105.0, lat - 35.0)
    dlng = _transform_lng(lng - 105.0, lat - 35.0)
    radlat = lat / 180.0 * PI
    magic = math.sin(radlat)
    magic = 1 - EE * magic * magic
    sqrtmagic = math.sqrt(magic)
    dlat = (dlat * 180.0) / ((A * (1 - EE)) / (magic * sqrtmagic) * PI)
    dlng = (dlng * 180.0) / (A / sqrtmagic * math.cos(radlat) * PI)
    return lng + dlng, lat + dlat


def gcj02_to_wgs84(lng, lat):
    """Iterative inverse transform, accurate to well under 1 metre."""
    if out_of_china(lng, lat):
        return lng, lat
    wlng, wlat = lng, lat
    for _ in range(6):
        glng, glat = wgs84_to_gcj02(wlng, wlat)
        wlng += lng - glng
        wlat += lat - glat
    return round(wlng, 7), round(wlat, 7)


def transform_coords(node, func):
    """Recursively apply func(lng, lat) -> (lng, lat) to every GeoJSON position."""
    if isinstance(node, list):
        if node and all(isinstance(v, (int, float)) and not isinstance(v, bool) for v in node[:2]):
            out = list(node)
            out[0], out[1] = func(float(node[0]), float(node[1]))
            return out
        return [transform_coords(child, func) for child in node]
    return node


def is_number(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool) or (
        isinstance(v, str) and v.replace(".", "", 1).replace("-", "", 1).isdigit()
    )


def feature_matches_park(feature):
    props = feature.get("properties") or {}
    for value in props.values():
        if isinstance(value, str):
            low = value.lower()
            if any(k in low for k in PARK_KEYWORDS):
                return True
        elif isinstance(value, (int, float)) and not isinstance(value, bool):
            continue
    return False


def write_geojson(path, features):
    data = {
        "type": "FeatureCollection",
        "name": os.path.splitext(os.path.basename(path))[0],
        "crs": {"type": "name", "properties": {"name": "urn:ogc:def:crs:OGC:1.3:CRS84"}},
        "features": features,
    }
    with open(path, "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False, separators=(",", ":"))


def run_test():
    p_lng, p_lat = 117.227267, 31.820567  # Amap-listed Hefei centre (GCJ-02)
    w_lng, w_lat = gcj02_to_wgs84(p_lng, p_lat)
    back_lng, back_lat = wgs84_to_gcj02(w_lng, w_lat)
    dx = (p_lng - w_lng) * 111320 * math.cos(math.radians(p_lat))
    dy = (p_lat - w_lat) * 110540
    print("[self-test] GCJ-02 input :", p_lng, p_lat)
    print("[self-test] WGS84 output :", w_lng, w_lat)
    print("[self-test] round-trip   :", round(back_lng, 7), round(back_lat, 7))
    print("[self-test] datum offset : approx %.1f m east, %.1f m north" % (dx, dy))
    print("[self-test] round-trip error: %.6f deg" % max(abs(back_lng - p_lng), abs(back_lat - p_lat)))


def main():
    args = sys.argv[1:]
    if "--test" in args:
        run_test()
        return

    do_convert = "--no-convert" not in args
    os.makedirs(INPUT_DIR, exist_ok=True)
    os.makedirs(OUTPUT_DIR, exist_ok=True)

    files = []
    for name in os.listdir(INPUT_DIR):
        if name.lower().endswith((".geojson", ".json")):
            files.append(os.path.join(INPUT_DIR, name))

    if not files:
        print("No .geojson/.json found in:", INPUT_DIR)
        print("Download GeoJSON layers from POI86 and copy them there, then rerun.")
        return

    all_park_features = []
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")

    for src in sorted(files):
        try:
            with open(src, "r", encoding="utf-8-sig") as f:
                data = json.load(f)
        except Exception as exc:
            print("SKIP (unreadable) %s: %s" % (os.path.basename(src), exc))
            continue

        if isinstance(data, dict) and data.get("type") == "FeatureCollection":
            features = data.get("features", [])
        elif isinstance(data, dict) and data.get("type") in ("Feature", "Point", "LineString", "Polygon", "MultiPolygon", "MultiLineString", "GeometryCollection"):
            features = [data if data.get("type") == "Feature" else {"type": "Feature", "properties": {}, "geometry": data}]
        else:
            print("SKIP (unsupported structure):", os.path.basename(src))
            continue

        if not features:
            print("SKIP (no features):", os.path.basename(src))
            continue

        converted = []
        for feature in features:
            geom = feature.get("geometry")
            if not geom or not geom.get("coordinates"):
                converted.append(feature)
                continue
            new_feature = dict(feature)
            coords = transform_coords(geom["coordinates"], gcj02_to_wgs84) if do_convert else geom["coordinates"]
            new_geom = dict(geom)
            new_geom["coordinates"] = coords
            new_feature["geometry"] = new_geom
            converted.append(new_feature)
            if feature_matches_park(feature):
                all_park_features.append(new_feature)

        stem = os.path.splitext(os.path.basename(src))[0]
        suffix = "wgs84" if do_convert else "asis"
        out_path = os.path.join(OUTPUT_DIR, "%s_%s.geojson" % (stem, suffix))
        write_geojson(out_path, converted)
        print("OK  %-40s -> %-46s %6d features" % (os.path.basename(src), os.path.basename(out_path), len(converted)))

    if all_park_features:
        parks_path = os.path.join(OUTPUT_DIR, "parks_%s.geojson" % ("wgs84" if do_convert else "asis"))
        write_geojson(parks_path, all_park_features)
        print("\nParks/green extracted: %d features -> %s" % (len(all_park_features), os.path.basename(parks_path)))
    else:
        print("\nNo park/green features matched keywords. POI86 'landuse' or POI category layer is required.")

    print("\nDone. Output dir:", OUTPUT_DIR)
    print("Reminder: verify alignment by loading an original file from input/ alongside its converted copy.")


if __name__ == "__main__":
    main()
