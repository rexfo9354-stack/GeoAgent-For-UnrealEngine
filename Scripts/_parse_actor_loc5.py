# -*- coding: utf-8 -*-
import base64
import datetime
import os
import struct

ROOT = r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap"


def extract_b64(data):
    text = data.decode("latin1")
    blobs = []
    alphabet = set("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=")
    i = 0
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


def decode_desc_xyz(path):
    data = open(path, "rb").read()
    blobs = extract_b64(data)
    if not blobs:
        return None
    raw = base64.b64decode(blobs[0] + "==")
    # search first plausible location triple near start of transform
    cands = []
    for off in range(0, min(len(raw) - 24, 220)):
        x, y, z = struct.unpack_from("<3d", raw, off)
        if all(abs(v) < 1e9 for v in (x, y, z)) and (abs(x) > 1000 or abs(y) > 1000):
            cands.append((off, x, y, z))
    return cands[:4]


def classify(path):
    t = datetime.datetime.fromtimestamp(os.path.getmtime(path))
    rewritten = t.year == 2026 and t.month == 12 and t.day == 21 and t.hour == 18 and t.minute in (8, 9)
    return t, rewritten


samples = {
    "rewritten_root": r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap\GameMap\0\01\AXDR3BR83C4464F28RSIFJ.uasset",
    "old_dup_root": r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap\GameMap\D\A0\XU01UX1JCEIK5FT6U5C8X2.uasset",
    "old_other_root": r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap\GameMap\0\06\3NEEKMS7T69PGSW1AHDPRE.uasset",
    "rewritten_child": r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap\GameMap\2\D3\2U4MUPIEPW692KE40R4STT.uasset",
    "old_child": r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap\GameMap\A\MW\YY93NVGFWGVX7FA0QS9GM9.uasset",
}

for name, path in samples.items():
    t, rewritten = classify(path)
    print("\n", name, os.path.basename(path), t, "rewritten" if rewritten else "old")
    print(" desc", decode_desc_xyz(path))

# stats: decode desc of rewritten vs not-rewritten root files
stats = {
    "rewritten_near": 0,
    "rewritten_far": 0,
    "rewritten_other": 0,
    "old_near": 0,
    "old_far": 0,
    "old_other": 0,
}
n_re = n_old = 0
for dirpath, _, files in os.walk(ROOT):
    for fn in files:
        if not fn.endswith(".uasset"):
            continue
        p = os.path.join(dirpath, fn)
        data = open(p, "rb").read()
        if b"_Root" not in data:
            continue
        t, rewritten = classify(p)
        cands = decode_desc_xyz(p) or []
        xyz = None
        for off, x, y, z in cands:
            xyz = (x, y, z)
            break
        bucket = "other"
        if xyz:
            x, y, z = xyz
            if abs(x) > 1.0e7 or abs(y) > 1.0e7:
                bucket = "far"
            elif abs(x) < 1.0e6 and abs(y) < 1.0e6:
                bucket = "near"
        if rewritten:
            n_re += 1
            stats["rewritten_" + bucket] += 1
            if n_re >= 80:
                pass
        else:
            n_old += 1
            stats["old_" + bucket] += 1
        if n_re >= 80 and n_old >= 80:
            break
    if n_re >= 80 and n_old >= 80:
        break

print("\nstats sample rewritten", n_re, "old", n_old)
print(stats)

# count rewritten roots vs leftover roots
rew_roots = old_roots = rew_all = old_all = 0
for dirpath, _, files in os.walk(ROOT):
    for fn in files:
        if not fn.endswith(".uasset"):
            continue
        p = os.path.join(dirpath, fn)
        t, rewritten = classify(p)
        if rewritten:
            rew_all += 1
        else:
            old_all += 1
        data = open(p, "rb").read()
        if b"_Root" in data:
            if rewritten:
                rew_roots += 1
            else:
                old_roots += 1
print("all rewritten", rew_all, "all old", old_all, "rewritten_roots", rew_roots, "old_roots", old_roots)
