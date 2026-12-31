# -*- coding: utf-8 -*-
"""Write Data Table rows for the Shushan building points.

The row type is the engine PCG point struct. Seed stores the 2 km chunk id
and is left as a metadata attribute so Attribute Partition can split instances.
Transform is mapped onto the point transform when the PCG graph is built.
"""
import csv
import math
import os
import struct

BIN_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\buildings_points.bin"
OUT_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\buildings_rows.csv"
CELL_M = 2000.0
COLUMNS = (
    "Name",
    "Transform",
    "Density",
    "BoundsMin",
    "BoundsMax",
    "Color",
    "Steepness",
    "Seed",
    "MetadataEntry",
)


def chunk_id(px, py):
    ix = int(math.floor((px / 100.0) / CELL_M))
    iy = int(math.floor((py / 100.0) / CELL_M))
    return (ix + 64) * 1000 + (iy + 64)


def main():
    with open(BIN_PATH, "rb") as handle:
        magic, version, count = struct.unpack("<4sII", handle.read(12))
        raw = handle.read(count * 40)
    if magic != b"SHPC" or version != 1 or len(raw) != count * 40:
        raise RuntimeError("bad point file")
    os.makedirs(os.path.dirname(OUT_PATH), exist_ok=True)
    cells = set()
    with open(OUT_PATH, "w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(COLUMNS)
        for index in range(count):
            px, py, pz, qx, qy, qz, qw, sx, sy, sz = struct.unpack_from("<10f", raw, index * 40)
            cell = chunk_id(px, py)
            cells.add(cell)
            writer.writerow(
                (
                    "b%d" % index,
                    (
                        "(Rotation=(X=%.7f,Y=%.7f,Z=%.7f,W=%.7f),"
                        "Translation=(X=%.3f,Y=%.3f,Z=%.3f),"
                        "Scale3D=(X=%.5f,Y=%.5f,Z=%.5f))"
                        % (qx, qy, qz, qw, px, py, pz, sx, sy, sz)
                    ),
                    "1.0",
                    "(X=-1.000000,Y=-1.000000,Z=-1.000000)",
                    "(X=1.000000,Y=1.000000,Z=1.000000)",
                    "(X=1.000000,Y=1.000000,Z=1.000000,W=1.000000)",
                    "0.5",
                    str(cell),
                    "-1",
                )
            )
    print("rows", count, "cells", len(cells), "bytes", os.path.getsize(OUT_PATH))


if __name__ == "__main__":
    main()
