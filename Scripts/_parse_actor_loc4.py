# -*- coding: utf-8 -*-
import base64
import datetime
import os
import struct

ROOT = r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap"
TARGET_LABEL = b"Shape_6704_Root"


def find_label(label):
    hits = []
    for dirpath, _, files in os.walk(ROOT):
        for fn in files:
            if not fn.endswith(".uasset"):
                continue
            p = os.path.join(dirpath, fn)
            data = open(p, "rb").read()
            if label in data:
                hits.append(p)
    return hits


def doubles_of_interest(data):
    far = []
    moved = []
    for off in range(0, len(data) - 8):
        d = struct.unpack_from("<d", data, off)[0]
        ad = abs(d)
        if 5.0e7 < ad < 5.3e7 or 3.51e8 < ad < 3.53e8:
            far.append((off, d))
        if 1000 < ad < 400000 and not (130000 < ad < 136000):
            moved.append((off, round(d, 3)))
    return far, moved


def extract_b64(data):
    # asset registry tags often store ActorMetaData as base64 ascii
    text = data.decode("latin1")
    blobs = []
    i = 0
    alphabet = set("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=")
    while i < len(text):
        if text[i] in alphabet:
            j = i
            while j < len(text) and text[j] in alphabet:
                j += 1
            if j - i >= 80:
                blobs.append(text[i:j])
            i = j
        else:
            i += 1
    return blobs


hits = find_label(TARGET_LABEL)
print("hits", hits)
for p in hits:
    data = open(p, "rb").read()
    print("\nFILE", p)
    print("mtime", datetime.datetime.fromtimestamp(os.path.getmtime(p)), "len", len(data))
    far, moved = doubles_of_interest(data)
    print("far", far)
    print("moved-like", moved[:20], "count", len(moved))
    blobs = extract_b64(data)
    print("b64 blobs", len(blobs), [len(b) for b in blobs[:6]])
    for b in blobs[:3]:
        try:
            raw = base64.b64decode(b + "==")
        except Exception as exc:
            print(" decode fail", exc)
            continue
        print(" decoded", len(raw))
        # search doubles in decoded desc
        found = []
        for off in range(0, len(raw) - 8):
            d = struct.unpack_from("<d", raw, off)[0]
            ad = abs(d)
            if 5.0e7 < ad < 5.3e7 or 3.51e8 < ad < 3.53e8 or (1000 < ad < 400000 and not (130000 < ad < 136000)):
                found.append((off, d))
        print(" desc doubles", found[:12])

# Also inspect scene actor package if present
print("\nsearch new_scene2 actor packages")
scene_hits = []
for dirpath, _, files in os.walk(ROOT):
    for fn in files:
        if not fn.endswith(".uasset"):
            continue
        p = os.path.join(dirpath, fn)
        data = open(p, "rb").read()
        if b"DatasmithSceneActor" in data and b"new_scene2" in data:
            scene_hits.append((datetime.datetime.fromtimestamp(os.path.getmtime(p)), p, len(data)))
print("scene_hits", scene_hits[:10], "count", len(scene_hits))
for t, p, ln in scene_hits[:3]:
    data = open(p, "rb").read()
    far, moved = doubles_of_interest(data)
    print(p, t, "far", far[:6], "moved", moved[:8])
    # handle coords
    for tv in (90020.0, -88790.0, -24700.0):
        print(" ", tv, "double", data.find(struct.pack("<d", tv)))
