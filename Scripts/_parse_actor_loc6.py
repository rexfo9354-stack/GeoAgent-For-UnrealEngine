# -*- coding: utf-8 -*-
import base64
import datetime
import os
import struct

ROOT = r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap"


def desc_location(path):
    data = open(path, "rb").read()
    text = data.decode("latin1")
    alphabet = set("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=")
    blob = None
    i = 0
    while i < len(text):
        if text[i] in alphabet:
            j = i
            while j < len(text) and text[j] in alphabet:
                j += 1
            if j - i >= 80:
                blob = text[i:j]
                break
            i = j
        else:
            i += 1
    if not blob:
        return None
    raw = base64.b64decode(blob + "==")
    # pick the last plausible xyz triple in the first 220 bytes with reasonable Z
    best = None
    for off in range(140, min(len(raw) - 24, 200)):
        x, y, z = struct.unpack_from("<3d", raw, off)
        if abs(x) < 1e9 and abs(y) < 1e9 and abs(z) < 1e6 and (abs(x) > 100 or abs(y) > 100):
            best = (x, y, z)
    return best


def is_rewritten(path):
    t = datetime.datetime.fromtimestamp(os.path.getmtime(path))
    return t.year == 2026 and t.month == 12 and t.day == 21 and t.hour == 18 and t.minute in (8, 9)


rew_near = rew_far = rew_none = 0
old_near = old_far = old_none = 0
rew_samples = []
old_far_samples = []
for dirpath, _, files in os.walk(ROOT):
    for fn in files:
        if not fn.endswith(".uasset"):
            continue
        p = os.path.join(dirpath, fn)
        loc = desc_location(p)
        rewritten = is_rewritten(p)
        if loc is None:
            if rewritten:
                rew_none += 1
            else:
                old_none += 1
            continue
        x, y, z = loc
        far = abs(x) > 1.0e7 or abs(y) > 1.0e7
        if rewritten:
            if far:
                rew_far += 1
            else:
                rew_near += 1
                if len(rew_samples) < 5:
                    rew_samples.append((os.path.basename(p), loc))
        else:
            if far:
                old_far += 1
                if len(old_far_samples) < 5:
                    old_far_samples.append((os.path.basename(p), loc))
            else:
                old_near += 1

print("rewritten near", rew_near, "far", rew_far, "none", rew_none)
print("old near", old_near, "far", old_far, "none", old_none)
print("rew samples", rew_samples)
print("old far samples", old_far_samples)
