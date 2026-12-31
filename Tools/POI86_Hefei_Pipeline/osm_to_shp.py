#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Convert an Overpass OSM XML extract into shapefiles for Cesium for Unreal testing.

Outputs (in ./output_shp/):
  hefei_roads.shp      - highway lines, with class + name attributes
  hefei_waterways.shp  - river/canal/stream lines
  hefei_water.shp      - water polygons (ways + relations)

Coordinates are kept as-is from OSM (WGS84 / EPSG:4326) - no datum shift needed.

Usage:
  python osm_to_shp.py <input.osm>
  python osm_to_shp.py            (defaults to hefei_core.osm in workspace root)
"""

import os
import sys
import xml.etree.ElementTree as ET

try:
    import shapefile
except ImportError:
    print("ERROR: pyshp not installed. Run: python -m pip install pyshp")
    sys.exit(1)

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_OSM = os.path.join(os.path.dirname(os.path.dirname(HERE)), "hefei_core.osm")
OUT_DIR = os.path.join(HERE, "output_shp")


def parse_osm(path):
    tree = ET.parse(path)
    root = tree.getroot()

    nodes = {}
    for n in root.findall("node"):
        nodes[n.get("id")] = (float(n.get("lon")), float(n.get("lat")))

    ways = []
    for w in root.findall("way"):
        tags = {}
        for t in w.findall("tag"):
            tags[t.get("k")] = t.get("v")
        # Support both 'out geom' (coords inline on <nd>) and plain (refs only).
        pts = []
        for nd in w.findall("nd"):
            if nd.get("lat") is not None and nd.get("lon") is not None:
                pts.append((float(nd.get("lon")), float(nd.get("lat"))))
            elif nd.get("ref") in nodes:
                pts.append(nodes[nd.get("ref")])
        ways.append({"id": w.get("id"), "tags": tags, "pts": pts})

    return nodes, ways


def write_shp(path, shape_type, records, fields):
    """records: list of (geometry, attrs_dict); fields: list of (name, type, size)."""
    if not records:
        print("  skip (no records):", os.path.basename(path))
        return
    w = shapefile.Writer(path, shapeType=shape_type)
    w.autoBalance = 1
    for name, ftype, size in fields:
        w.field(name, ftype, size)
    for geom, attrs in records:
        if shape_type == shapefile.POLYLINE:
            w.line([geom])
        elif shape_type == shapefile.POLYGON:
            w.poly([geom])
        w.record(*[attrs.get(f[0], "") for f in fields])
    w.close()
    print("  wrote %-22s %5d features" % (os.path.basename(path), len(records)))


def main():
    osm_path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_OSM
    if not os.path.exists(osm_path):
        print("OSM file not found:", osm_path)
        sys.exit(1)

    os.makedirs(OUT_DIR, exist_ok=True)
    print("Reading:", osm_path)
    nodes, ways = parse_osm(osm_path)
    print("  nodes: %d, ways: %d" % (len(nodes), len(ways)))

    roads, waterways, water = [], [], []

    for way in ways:
        tags = way["tags"]
        pts = way["pts"]
        if len(pts) < 2:
            continue
        attrs = {
            "osm_id": way["id"],
            "name": tags.get("name", ""),
            "fclass": tags.get("highway", tags.get("waterway", tags.get("natural", ""))),
        }

        if "highway" in tags:
            roads.append((pts, attrs))
        elif "waterway" in tags:
            waterways.append((pts, attrs))
        elif tags.get("natural") == "water":
            if pts[0] == pts[-1]:
                water.append((pts, attrs))

    road_fields = [("osm_id", "C", 20), ("name", "C", 80), ("fclass", "C", 30)]
    write_shp(os.path.join(OUT_DIR, "hefei_roads.shp"), shapefile.POLYLINE, roads, road_fields)
    write_shp(os.path.join(OUT_DIR, "hefei_waterways.shp"), shapefile.POLYLINE, waterways, road_fields)
    write_shp(os.path.join(OUT_DIR, "hefei_water.shp"), shapefile.POLYGON, water, road_fields)

    # write a .prj (WGS84) so GIS/Cesium reads the CRS correctly
    prj = 'GEOGCS["GCS_WGS_1984",DATUM["D_WGS_1984",SPHEROID["WGS_1984",6378137.0,298.257223563]],PRIMEM["Greenwich",0.0],UNIT["Degree",0.0174532925199433]]'
    for name in ("hefei_roads", "hefei_waterways", "hefei_water"):
        p = os.path.join(OUT_DIR, name + ".prj")
        if os.path.exists(os.path.join(OUT_DIR, name + ".shp")):
            with open(p, "w", encoding="utf-8") as f:
                f.write(prj)

    print("Output dir:", OUT_DIR)


if __name__ == "__main__":
    main()
