# -*- coding: utf-8 -*-
import datetime
import os
import struct

root = r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap"
rewritten = []
old = []
for dirpath, _, files in os.walk(root):
    for fn in files:
        if not fn.endswith(".uasset"):
            continue
        p = os.path.join(dirpath, fn)
        st = os.stat(p)
        t = datetime.datetime.fromtimestamp(st.st_mtime)
        if t.year == 2026 and t.month == 12 and t.day == 21 and t.hour == 18 and t.minute == 9:
            rewritten.append((st.st_size, p))
        elif t.date() != datetime.date(2026, 12, 21) and st.st_size < 8000:
            if len(old) < 3:
                old.append((st.st_size, p, t))

print("rewritten_count", len(rewritten))
rewritten.sort()
samples = [rewritten[0][1], rewritten[len(rewritten)//2][1], rewritten[-1][1]] if rewritten else []
print("old_samples", old[:3])


def find_all(data, name):
    hits = []
    start = 0
    while True:
        i = data.find(name, start)
        if i < 0:
            break
        hits.append(i)
        start = i + 1
    return hits


def scan_file(path):
    data = open(path, "rb").read()
    t = datetime.datetime.fromtimestamp(os.path.getmtime(path))
    print("\nFILE", path)
    print("len", len(data), "mtime", t)
    print("header", data[:32])
    for key in (b"RelativeLocation", b"RelativeLocation\x00", b"ActorLabel"):
        hits = find_all(data, key)
        print(key, "count", len(hits), "hits", hits[:6])
        for h in hits[:2]:
            chunk = data[max(0, h - 16): h + 80]
            print("  around", "".join(chr(b) if 32 <= b < 127 else "." for b in chunk))
            for off in range(h, min(h + 64, len(data) - 24)):
                ds = struct.unpack_from("<3d", data, off)
                if all(abs(x) < 1e10 for x in ds) and any(abs(x) > 500 for x in ds):
                    print("   d@", off, ds)
                    break
            for off in range(h, min(h + 64, len(data) - 12)):
                fs = struct.unpack_from("<3f", data, off)
                if all(abs(x) < 1e10 for x in fs) and any(abs(x) > 500 for x in fs):
                    print("   f@", off, fs)
                    break
    targets = [12033.0, -283238.7, 51799543.0, -352481669.0, 90020.0, -88790.0, 51721556.0, -352676118.0]
    for tv in targets:
        bd = struct.pack("<d", tv)
        bf = struct.pack("<f", float(tv))
        print("target", tv, "double", data.find(bd), "float", data.find(bf))
    # scan all doubles in expected ranges
    far = near = 0
    far_ex = near_ex = None
    for off in range(0, len(data) - 8):
        d = struct.unpack_from("<d", data, off)[0]
        if 5.0e7 < d < 5.3e7 or -3.53e8 < d < -3.51e8:
            far += 1
            if far_ex is None:
                far_ex = (off, d)
        if 80000 < d < 320000 or -400000 < d < -80000:
            near += 1
            if near_ex is None:
                near_ex = (off, d)
    print("range_hits far", far, far_ex, "near", near, near_ex)
    # strings of interest
    text = "".join(chr(b) if 32 <= b < 127 else "\n" for b in data)
    labels = [s for s in text.split("\n") if s.startswith("Shape") or s in ("new_scene2", "RelativeLocation", "Datasmith")]
    print("labels", labels[:12])


for p in samples:
    scan_file(p)
for _, p, _ in old[:2]:
    scan_file(p)
