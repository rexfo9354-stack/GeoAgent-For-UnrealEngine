# -*- coding: utf-8 -*-
import struct
from collections import Counter

path = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\buildings_points.bin"
with open(path, "rb") as handle:
    magic, version, count = struct.unpack("<4sII", handle.read(12))
    raw = handle.read(count * 40)

def occupied(cell_m):
    cells = Counter()
    for index in range(count):
        px, py = struct.unpack_from("<2f", raw, index * 40)
        ix = int(px / 100.0 // cell_m)
        iy = int(py / 100.0 // cell_m)
        cells[(ix, iy)] += 1
    return len(cells), max(cells.values()), min(cells.values())

for size in (1000, 2000, 4000, 5000):
    n, hi, lo = occupied(size)
    print(size, "cells", n, "max", hi, "min", lo)
