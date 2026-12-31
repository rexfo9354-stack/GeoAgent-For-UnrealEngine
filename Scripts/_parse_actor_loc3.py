# -*- coding: utf-8 -*-
import datetime
import os
import struct

NEW = r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap\GameMap\0\01\AXDR3BR83C4464F28RSIFJ.uasset"
ROOT = r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap"


def strings_around(data, start, end):
    chunk = data[start:end]
    print("ascii", "".join(chr(b) if 32 <= b < 127 else "." for b in chunk))


def dump_range(path, a, b):
    data = open(path, "rb").read()
    print("\nFILE", path, "len", len(data), "mtime", datetime.datetime.fromtimestamp(os.path.getmtime(path)))
    strings_around(data, a, b)
    for off in range(a, min(b, len(data) - 8)):
        d = struct.unpack_from("<d", data, off)[0]
        if abs(d) > 10 and abs(d) < 1e9:
            print("  d@%d %.6f" % (off, d))


dump_range(NEW, 4900, 5360)

# find a Dec 10 root file
old_root = None
for dirpath, _, files in os.walk(ROOT):
    for fn in files:
        if not fn.endswith(".uasset"):
            continue
        p = os.path.join(dirpath, fn)
        t = datetime.datetime.fromtimestamp(os.path.getmtime(p))
        if t.date() != datetime.date(2026, 12, 10):
            continue
        data = open(p, "rb").read()
        if b"RelativeLocation" in data and b"_Root" in data:
            old_root = p
            break
    if old_root:
        break

print("\nold_root", old_root)
if old_root:
    data = open(old_root, "rb").read()
    far = []
    nearish = []
    for off in range(0, len(data) - 8):
        d = struct.unpack_from("<d", data, off)[0]
        if 5.0e7 < abs(d) < 5.3e7 or 3.51e8 < abs(d) < 3.53e8:
            far.append((off, d))
        if 10000 < abs(d) < 400000 and not (130000 < abs(d) < 132000):
            nearish.append((off, d))
    print("old far", far[:8], "count", len(far))
    print("old nearish", nearish[:8], "count", len(nearish))
    if far:
        dump_range(old_root, max(0, far[0][0] - 80), far[0][0] + 80)
    # dump end of file where new loc lived
    dump_range(old_root, max(0, len(data) - 400), len(data))

# child actor rewritten
child = None
for dirpath, _, files in os.walk(ROOT):
    for fn in files:
        if not fn.endswith(".uasset"):
            continue
        p = os.path.join(dirpath, fn)
        t = datetime.datetime.fromtimestamp(os.path.getmtime(p))
        if not (t.year == 2026 and t.month == 12 and t.day == 21 and t.hour == 18 and t.minute in (8, 9)):
            continue
        data = open(p, "rb").read()
        if b"StaticMeshActor" in data and b"_Root" not in data.split(b"ActorLabel")[1][:80]:
            child = p
            break
    if child:
        break
print("\nchild", child)
if child:
    data = open(child, "rb").read()
    far = []
    nearish = []
    for off in range(0, len(data) - 8):
        d = struct.unpack_from("<d", data, off)[0]
        if 5.0e7 < abs(d) < 5.3e7 or 3.51e8 < abs(d) < 3.53e8:
            far.append((off, d))
        if 10000 < abs(d) < 400000 and not (130000 < abs(d) < 132000):
            nearish.append((off, d))
    print("child far", far[:8], "count", len(far))
    print("child nearish", nearish[:12], "count", len(nearish))
    if far:
        dump_range(child, max(0, far[0][0] - 40), far[0][0] + 80)
    if nearish:
        dump_range(child, max(0, nearish[0][0] - 40), nearish[0][0] + 80)

# count how many rewritten roots still contain far XY
far_roots = 0
new_roots = 0
both = 0
checked = 0
for dirpath, _, files in os.walk(ROOT):
    for fn in files:
        if not fn.endswith(".uasset"):
            continue
        p = os.path.join(dirpath, fn)
        t = datetime.datetime.fromtimestamp(os.path.getmtime(p))
        if not (t.year == 2026 and t.month == 12 and t.day == 21 and t.hour == 18 and t.minute in (8, 9)):
            continue
        data = open(p, "rb").read()
        if b"_Root" not in data:
            continue
        checked += 1
        has_far = False
        has_new = False
        for off in range(0, len(data) - 8):
            d = struct.unpack_from("<d", data, off)[0]
            if 5.0e7 < d < 5.3e7:
                has_far = True
            if 1000 < d < 400000:
                has_new = True
        if has_far:
            far_roots += 1
        if has_new:
            new_roots += 1
        if has_far and has_new:
            both += 1
        if checked >= 200:
            break
    if checked >= 200:
        break
print("\nsample rewritten roots", checked, "has_farX", far_roots, "has_newX", new_roots, "both", both)
