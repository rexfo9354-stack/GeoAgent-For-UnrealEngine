# -*- coding: utf-8 -*-
import os

rb_root = r"D:\$RECYCLE.BIN\S-1-5-21-1056548343-1969885636-393369807-1000"
print("rb_root exists", os.path.exists(rb_root))
try:
    names = os.listdir(rb_root)
except Exception as exc:
    print("listdir rb_root", exc)
    names = []
print("rb entries", len(names))
for name in names:
    print(" ", name)

target = os.path.join(rb_root, "$RTP3G55")
print("target exists", os.path.exists(target), target)
if os.path.exists(target):
    try:
        kids = os.listdir(target)
        print("target children", len(kids), kids[:20])
    except Exception as exc:
        print("target listdir", exc)
    n = 0
    sample = []
    for dp, dns, fns in os.walk(target):
        for fn in fns:
            if fn.lower().endswith(".uasset"):
                n += 1
                if len(sample) < 5:
                    sample.append(os.path.join(dp, fn))
    print("uasset", n)
    print("sample", sample)

# also scan recycle for any GameMap-like folders
for name in names:
    p = os.path.join(rb_root, name)
    if os.path.isdir(p):
        try:
            kids = os.listdir(p)[:8]
        except Exception:
            kids = ["<denied>"]
        print("dir", name, "kids", kids)
