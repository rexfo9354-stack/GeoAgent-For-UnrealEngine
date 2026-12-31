# -*- coding: utf-8 -*-
import base64
import datetime
import os
import struct

ROOT = r"D:\UrealEngie\gameBaseFatapro\Content\__ExternalActors__\GameMap"


def decoded_desc(path):
    data = open(path, "rb").read()
    text = data.decode("latin1")
    alphabet = set("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=")
    i = 0
    blob = None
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
    return base64.b64decode(blob + "==")


def has_far(raw):
    for off in range(0, len(raw) - 8):
        d = struct.unpack_from("<d", raw, off)[0]
        if abs(d) > 1.0e7:
            return True, d
    return False, None


def is_rewritten(path):
    t = datetime.datetime.fromtimestamp(os.path.getmtime(path))
    return t.year == 2026 and t.month == 12 and t.day == 21 and t.hour == 18 and t.minute in (8, 9)


rew_far = rew_ok = old_far = old_ok = none = 0
rew_far_ex = []
old_far_ex = []
for dirpath, _, files in os.walk(ROOT):
    for fn in files:
        if not fn.endswith(".uasset"):
            continue
        p = os.path.join(dirpath, fn)
        raw = decoded_desc(p)
        if raw is None:
            none += 1
            continue
        far, val = has_far(raw)
        rewritten = is_rewritten(p)
        if rewritten:
            if far:
                rew_far += 1
                if len(rew_far_ex) < 8:
                    rew_far_ex.append((fn, val))
            else:
                rew_ok += 1
        else:
            if far:
                old_far += 1
                if len(old_far_ex) < 8:
                    old_far_ex.append((fn, val))
            else:
                old_ok += 1

print("rewritten far_desc", rew_far, "no_far", rew_ok)
print("old far_desc", old_far, "no_far", old_ok, "none", none)
print("rew far examples", rew_far_ex)
print("old far examples", old_far_ex)

# confirm a few rewritten packages contain near handle-range coords
shown = 0
for dirpath, _, files in os.walk(ROOT):
    for fn in files:
        if not fn.endswith(".uasset"):
            continue
        p = os.path.join(dirpath, fn)
        if not is_rewritten(p):
            continue
        raw = decoded_desc(p)
        vals = []
        for off in range(0, len(raw) - 8):
            d = struct.unpack_from("<d", raw, off)[0]
            if 1000 < abs(d) < 1.0e6:
                vals.append(round(d, 1))
        print("sample", fn, vals[:8])
        shown += 1
        if shown >= 6:
            break
    if shown >= 6:
        break
