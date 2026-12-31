# -*- coding: utf-8 -*-
import datetime
import os
import struct

ROOT = r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap"


def iter_uassets():
    for dirpath, _, files in os.walk(ROOT):
        for fn in files:
            if fn.endswith(".uasset"):
                yield os.path.join(dirpath, fn)


def count_window(start, end):
    n = 0
    for p in iter_uassets():
        t = datetime.datetime.fromtimestamp(os.path.getmtime(p))
        if start <= t <= end:
            n += 1
    return n


print("files 18:07-18:10", count_window(datetime.datetime(2026, 12, 21, 18, 7, 0), datetime.datetime(2026, 12, 21, 18, 10, 0)))
print("files 18:08-18:10", count_window(datetime.datetime(2026, 12, 21, 18, 8, 0), datetime.datetime(2026, 12, 21, 18, 10, 0)))
print("files after 18:09:50", count_window(datetime.datetime(2026, 12, 21, 18, 9, 50), datetime.datetime(2026, 12, 21, 18, 20, 0)))


def dump_doubles_near(path, offset, radius=48):
    data = open(path, "rb").read()
    print("\nFILE", os.path.basename(path), "len", len(data))
    begin = max(0, offset - radius)
    end = min(len(data) - 8, offset + radius)
    for off in range(begin, end):
        d = struct.unpack_from("<d", data, off)[0]
        if abs(d) > 1000 and abs(d) < 1e9:
            f = struct.unpack_from("<f", data, off)[0]
            print("  d@%d = %.6f   f=%.6f" % (off, d, f))
    # 24-byte vector starting at offset
    if offset + 24 <= len(data):
        print("  vec3d@", offset, struct.unpack_from("<3d", data, offset))
    if offset + 12 <= len(data):
        print("  vec3f@", offset, struct.unpack_from("<3f", data, offset))


def parse_names(path):
    data = open(path, "rb").read()
    # UE5.3 FPackageFileSummary starts with tag, then legacy version negative
    tag, legacy = struct.unpack_from("<Ii", data, 0)
    print("tag", hex(tag), "legacy", legacy)
    # After several version ints, name count/offset appear. Brute: find name map by scanning known names.
    names = []
    # fallback: collect length-prefixed ascii names near header
    # Search for RelativeLocation in file, then try nearby name indices in payload.
    idx = data.find(b"RelativeLocation")
    print("RelativeLocation string at", idx)
    if idx < 0:
        return data, None
    # FName is typically int32 index + int32 number. Search payload after header for a stable pattern is hard.
    # Dump 96 bytes after every occurrence of the name-map entry.
    print("name entry bytes", data[idx:idx + 32])
    return data, idx


# pick root actor rewritten at 18:09 that contains RelativeLocation
picked = []
for p in iter_uassets():
    t = datetime.datetime.fromtimestamp(os.path.getmtime(p))
    if not (t.year == 2026 and t.month == 12 and t.day == 21 and t.hour == 18 and t.minute in (8, 9)):
        continue
    data = open(p, "rb").read()
    if b"RelativeLocation" in data and b"_Root" in data:
        picked.append(p)
        if len(picked) >= 4:
            break

print("picked", picked)

# also pick a Dec 10 file
old = r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap\GameMap\0\04\QYJ7KYOUBKVIJN6MOAI12T.uasset"

for p in picked:
    data = open(p, "rb").read()
    print("\n====", os.path.basename(p), "mtime", datetime.datetime.fromtimestamp(os.path.getmtime(p)))
    labels = []
    text = "".join(chr(b) if 32 <= b < 127 else "\n" for b in data)
    for s in text.split("\n"):
        if s.startswith("Shape") and s.endswith("_Root"):
            labels.append(s)
    print("labels", labels[:4])
    # find far/near doubles
    far = []
    near = []
    for off in range(0, len(data) - 8):
        d = struct.unpack_from("<d", data, off)[0]
        if 5.0e7 < abs(d) < 5.3e7 or 3.51e8 < abs(d) < 3.53e8:
            far.append((off, d))
        if 10000 < abs(d) < 400000 and not (130000 < abs(d) < 132000):
            near.append((off, d))
    print("far doubles", far[:8], "count", len(far))
    print("near doubles", near[:12], "count", len(near))
    if far:
        dump_doubles_near(p, far[0][0])
        if len(far) > 1:
            dump_doubles_near(p, far[1][0])

print("\n==== old file doubles ====")
data = open(old, "rb").read()
far = []
for off in range(0, len(data) - 8):
    d = struct.unpack_from("<d", data, off)[0]
    if 5.0e7 < abs(d) < 5.3e7 or 3.51e8 < abs(d) < 3.53e8:
        far.append((off, d))
print("old far", far[:8], "count", len(far))

# Search compressed? look for zlib header
print("zlib?", data.find(b"\x78\x9c"), data.find(b"\x78\xda"))
