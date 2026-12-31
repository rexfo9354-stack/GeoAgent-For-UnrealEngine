# -*- coding: utf-8 -*-
"""Offline scan of ExternalActor packages for remaining Shape duplicates."""
import os
import re
import struct
from collections import Counter, defaultdict

ROOT = r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap"
OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\offline_remain_dupes.txt"
OFFSET = (90020.0, -88790.0, -24700.0)
LABEL_RE = re.compile(rb"Shape(?:_\d+)?(?:_Root)?")


def extract_label(data):
    hits = LABEL_RE.findall(data)
    if not hits:
        return ""
    # prefer the longest / last Shape label
    labels = [h.decode("ascii") for h in hits]
    labels.sort(key=lambda s: (s.endswith("_Root"), len(s), s))
    return labels[-1]


def extract_loc(data):
    # Prefer a tightly packed xyz triple in city ranges.
    best = None
    for off in range(0, len(data) - 24, 4):
        x, y, z = struct.unpack_from("<3d", data, off)
        if not all(abs(v) < 1.0e6 for v in (x, y, z)):
            continue
        if abs(x) < 100 and abs(y) < 100:
            continue
        if abs(z) > 50000:
            continue
        # city buildings sit roughly in these bands
        if abs(x) > 700000 or abs(y) > 500000:
            continue
        best = (x, y, z, off)
    return best


meshes = []
roots = []
no_label = 0
no_loc = 0
total = 0
for dirpath, _, files in os.walk(ROOT):
    for fn in files:
        if not fn.endswith(".uasset"):
            continue
        total += 1
        path = os.path.join(dirpath, fn)
        data = open(path, "rb").read()
        label = extract_label(data)
        if not label.startswith("Shape"):
            no_label += 1
            continue
        loc = extract_loc(data)
        if loc is None:
            no_loc += 1
            continue
        row = {"label": label, "xyz": loc[:3], "path": path}
        if label.endswith("_Root"):
            roots.append(row)
        else:
            meshes.append(row)

lines = []
def log(msg):
    lines.append(str(msg))

log("total_uasset %d meshes %d roots %d no_shape_label %d no_loc %d" % (
    total, len(meshes), len(roots), no_label, no_loc
))

by_label = defaultdict(list)
for m in meshes:
    by_label[m["label"]].append(m)
dup = {k: v for k, v in by_label.items() if len(v) > 1}
log("unique_mesh_labels %d dup_label_groups %d" % (len(by_label), len(dup)))

offset_ok = 0
for label, group in dup.items():
    if len(group) != 2:
        continue
    a, b = group[0]["xyz"], group[1]["xyz"]
    dx, dy, dz = a[0] - b[0], a[1] - b[1], a[2] - b[2]
    if abs(abs(dx) - abs(OFFSET[0])) < 50 and abs(abs(dy) - abs(OFFSET[1])) < 50:
        offset_ok += 1
log("dup_label_near_handle_offset %d" % offset_ok)

high = sum(1 for m in meshes if m["xyz"][2] > -10000)
low = sum(1 for m in meshes if m["xyz"][2] <= -10000)
log("mesh_high %d mesh_low %d" % (high, low))

# sample
for m in meshes[:5]:
    log("sample %s %.1f,%.1f,%.1f" % (m["label"], m["xyz"][0], m["xyz"][1], m["xyz"][2]))

open(OUT, "w", encoding="utf-8").write("\n".join(lines) + "\n")
print("\n".join(lines))
