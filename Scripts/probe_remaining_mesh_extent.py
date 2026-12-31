# -*- coding: utf-8 -*-
"""Measure remaining building XY extent against the saved loaded editor region."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_remaining_mesh_extent.txt"
MINX, MINY, MAXX, MAXY = -102480.867188, -102536.195312, 102491.187500, 102276.851562


def log(msg):
    unreal.log("MESH_EXTENT " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")

result = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
descs = list(result[-1] or []) if isinstance(result, tuple) else list(result or [])
xs = []
ys = []
zs = []
inside = 0
samples_in = []
samples_out = []
for desc in descs:
    label = str(desc.label or "")
    cls = desc.native_class.get_name() if desc.native_class else ""
    if not (label.startswith("Shape") and cls == "StaticMeshActor" and not label.endswith("_Root")):
        continue
    bounds = desc.bounds
    x = (bounds.min.x + bounds.max.x) * 0.5
    y = (bounds.min.y + bounds.max.y) * 0.5
    z = (bounds.min.z + bounds.max.z) * 0.5
    xs.append(x)
    ys.append(y)
    zs.append(z)
    in_region = MINX <= x <= MAXX and MINY <= y <= MAXY
    if in_region:
        inside += 1
        if len(samples_in) < 5:
            samples_in.append((label, x, y, z))
    elif len(samples_out) < 5:
        samples_out.append((label, x, y, z))

log("count %d inside_saved_region %d" % (len(xs), inside))
if xs:
    log("extent x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f" % (
        min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)
    ))
    log("center %.1f,%.1f,%.1f" % (
        sum(xs) / len(xs), sum(ys) / len(ys), sum(zs) / len(zs)
    ))
for label, x, y, z in samples_in:
    log("sample_in %s %.1f,%.1f,%.1f" % (label, x, y, z))
for label, x, y, z in samples_out:
    log("sample_out %s %.1f,%.1f,%.1f" % (label, x, y, z))
log("DONE")
