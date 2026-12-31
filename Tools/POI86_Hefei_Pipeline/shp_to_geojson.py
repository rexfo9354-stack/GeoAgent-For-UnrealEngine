#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Convert the generated shapefiles to GeoJSON (WGS84) for Cesium for Unreal.

Usage: python shp_to_geojson.py
Reads  ./output_shp/*.shp -> writes ./output_geojson/*.geojson
"""

import os
import json
import shapefile

HERE = os.path.dirname(os.path.abspath(__file__))
SHP_DIR = os.path.join(HERE, "output_shp")
OUT_DIR = os.path.join(HERE, "output_geojson")


def shp_to_geojson(shp_path, out_path):
    r = shapefile.Reader(shp_path)
    fields = [f[0] for f in r.fields[1:]]
    stype = r.shapeType
    features = []
    for shape, rec in zip(r.shapes(), r.records()):
        props = dict(zip(fields, rec))
        pts = shape.points
        if stype == shapefile.POLYLINE:
            parts = list(shape.parts) + [len(pts)]
            coords = []
            for i in range(len(parts) - 1):
                coords.append([[round(x, 6), round(y, 6)] for x, y in pts[parts[i]:parts[i + 1]]])
            geom = {"type": "MultiLineString", "coordinates": coords} if len(coords) > 1 else {"type": "LineString", "coordinates": coords[0]}
        elif stype == shapefile.POLYGON:
            parts = list(shape.parts) + [len(pts)]
            rings = [[[round(x, 6), round(y, 6)] for x, y in pts[parts[i]:parts[i + 1]]] for i in range(len(parts) - 1)]
            geom = {"type": "Polygon", "coordinates": rings}
        else:
            continue
        features.append({"type": "Feature", "properties": props, "geometry": geom})

    fc = {"type": "FeatureCollection", "name": os.path.splitext(os.path.basename(shp_path))[0], "features": features}
    with open(out_path, "w", encoding="utf-8") as f:
        json.dump(fc, f, ensure_ascii=False, separators=(",", ":"))
    print("  %-22s -> %-26s %5d features" % (os.path.basename(shp_path), os.path.basename(out_path), len(features)))


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    for name in ("hefei_roads", "hefei_waterways", "hefei_water"):
        src = os.path.join(SHP_DIR, name + ".shp")
        if os.path.exists(src):
            shp_to_geojson(src, os.path.join(OUT_DIR, name + ".geojson"))
    print("Output:", OUT_DIR)


if __name__ == "__main__":
    main()
