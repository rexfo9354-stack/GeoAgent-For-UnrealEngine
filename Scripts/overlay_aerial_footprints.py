# -*- coding: utf-8 -*-
"""Draw Baidu building footprints on the Shushan aerial GeoTIFF.

This is the registration check for the patch already placed as
ShushanAerialMap. It does not touch the city PCG graph.
"""
import math
import os

import shapefile
from PIL import Image, ImageDraw

TIF = r"D:\地图.tif"
SHP = r"E:\_UE5课件\地理空间数字云poi86.com\蜀山区shp\蜀山区_建筑_百度.shp"
OUT = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\aerial_footprint_overlay.jpg"
CROP = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\aerial_footprint_crop.jpg"

TIE_X = 13045222.023612456
TIE_Y = 3745014.1366126356
PIXEL_M = 0.2985821417389814
MERC = 20037508.342789244


def mercator(lon, lat):
    x = lon / 180.0 * MERC
    lat_r = math.radians(lat)
    y = math.log(math.tan(math.pi / 4.0 + lat_r / 2.0)) / math.pi * MERC
    return x, y


def to_pixel(lon, lat):
    x, y = mercator(lon, lat)
    col = (x - TIE_X) / PIXEL_M
    row = (TIE_Y - y) / PIXEL_M
    return col, row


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
    image = Image.open(TIF).convert("RGB")
    width, height = image.size
    draw = ImageDraw.Draw(image)
    inside = 0
    crossing = 0
    drawn = 0
    reader = shapefile.Reader(SHP, encoding="utf-8")
    for shape in reader.shapes():
        ring = exterior(shape)
        if len(ring) < 3:
            continue
        pixels = [to_pixel(lon, lat) for lon, lat in ring]
        cols = [p[0] for p in pixels]
        rows = [p[1] for p in pixels]
        if max(cols) < 0 or min(cols) > width or max(rows) < 0 or min(rows) > height:
            continue
        cx = sum(cols) / len(cols)
        cy = sum(rows) / len(rows)
        hits = sum(1 for c, r in pixels if 0 <= c < width and 0 <= r < height)
        if 0 <= cx < width and 0 <= cy < height:
            inside += 1
            color = (0, 255, 255)
        else:
            crossing += 1
            color = (255, 80, 40)
        if hits == 0 and not (0 <= cx < width and 0 <= cy < height):
            continue
        flat = []
        for col, row in pixels:
            flat.extend((col, row))
        draw.line(flat + flat[:2], fill=color, width=2)
        drawn += 1
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    image.save(OUT, quality=85)
    crop = image.crop((900, 700, 1700, 1400))
    crop.save(CROP, quality=90)
    print("drawn", drawn, "centroid_inside", inside, "edge", crossing)
    print(OUT)


if __name__ == "__main__":
    main()
