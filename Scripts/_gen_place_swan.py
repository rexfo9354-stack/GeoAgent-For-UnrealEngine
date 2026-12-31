# -*- coding: utf-8 -*-
"""Generate place_swan_lake_task.py from show_dashu_task.py template."""
from pathlib import Path

dst = Path(r"D:\UrealEngie\gameBaseFatapro\Scripts\place_swan_lake_task.py")
text = Path(r"D:\UrealEngie\gameBaseFatapro\Scripts\show_dashu_task.py").read_text(encoding="utf-8")

old_head = '''"""Draw the GIS-map task from the live mag-proxy, using the page's own extrusion style.

Geometry, names, altitudes and corridor width all come from the API.
MAP-DS-2026-1201 is only the task key shown on the page, not stored coordinates.
"""
import json
import math
import urllib.request
import unreal

API = "http://127.0.0.1:5500/mag-proxy"
TASK_CODE = "MAP-DS-2026-1201"
STATUS = r"D:\\UrealEngie\\gameBaseFatapro\\Saved\\dashu_task_status.txt"
MAT_DIR = "/Game/GIS"
MAT_PATH = MAT_DIR + "/M_GisLightWall"
PREFIX = "GisTask"

LON0 = math.radians(117.17079)
LAT0 = math.radians(31.84059)
H0 = 284.0'''

new_head = '''"""Place MAP-DS-2026-1201 relocated to Hefei Swan Lake, including personnel zone.

Reads Saved/swan_lake_task.json (coordinates pre-shifted to Swan Lake).
Run locate_swan_lake.py first so Cesium origin matches.
"""
import json
import math
import unreal

DATA = r"D:\\UrealEngie\\gameBaseFatapro\\Saved\\swan_lake_task.json"
STATUS = r"D:\\UrealEngie\\gameBaseFatapro\\Saved\\swan_lake_task_status.txt"
MAT_DIR = "/Game/GIS"
MAT_PATH = MAT_DIR + "/M_GisLightWall"
PREFIX = "GisTask"

LON0 = math.radians(117.2416)
LAT0 = math.radians(31.8228)
H0 = 20.0'''

if old_head not in text:
    raise SystemExit("head block not found")
text = text.replace(old_head, new_head, 1)

text = text.replace(
    '''    "map_note": (1.0, 1.0, 1.0),
}
STRONG = {
    "restricted_zone",
    "temp_restricted_zone",
    "military_zone",
    "safety_boundary",
    "em_sensitive_zone",
    "geo_fence",
}''',
    '''    "map_note": (1.0, 1.0, 1.0),
    "project_area": (0.345, 0.651, 1.0),
    "personnel_zone": (0.20, 0.85, 0.95),
}
STRONG = {
    "restricted_zone",
    "temp_restricted_zone",
    "military_zone",
    "safety_boundary",
    "em_sensitive_zone",
    "geo_fence",
    "personnel_zone",
}''',
    1,
)

text = text.replace("ORIGIN = ecef(117.17079, 31.84059, H0)", "ORIGIN = ecef(117.2416, 31.8228, H0)", 1)
text = text.replace(
    'def log(msg):\n    unreal.log("TASKVIEW " + str(msg))',
    'def log(msg):\n    unreal.log("SWANTASK " + str(msg))',
    1,
)

text = text.replace(
    '''def api_get(path):
    with urllib.request.urlopen(API + path, timeout=20) as resp:
        payload = json.loads(resp.read().decode("utf-8"))
    if payload.get("code") != 200:
        raise RuntimeError("%s -> %s" % (path, payload.get("msg")))
    return payload.get("data")


''',
    "",
    1,
)

old_load = '''open(STATUS, "w", encoding="utf-8").write("")
missions = api_get("/mag/mission/list?pageNum=1&pageSize=50")
mission = next((row for row in (missions.get("rows") or []) if row.get("code") == TASK_CODE), None)
if mission is None:
    log("mission missing %s" % TASK_CODE)
    raise RuntimeError("mission missing")
project_id = mission.get("projectId")
log("mission %s project %s" % (mission.get("code"), project_id))

rows = []
page = 1
total = None
while page < 20:
    data = api_get("/mag/spatial/list?pageNum=%d&pageSize=100&projectId=%s" % (page, project_id))
    batch = data.get("rows") or []
    total = data.get("total", total)
    rows.extend(batch)
    if not batch or (total is not None and len(rows) >= int(total)):
        break
    page += 1
rows = [row for row in rows if row.get("status") != "deleted"]
log("spatial %d" % len(rows))

plans = api_get("/mag/plan/list?pageNum=1&pageSize=20&missionId=%s" % mission.get("id"))
plan_rows = [
    row for row in (plans.get("rows") or [])
    if row.get("missionId") == mission.get("id") and row.get("routeJson")
]
log("plans %d" % len(plan_rows))
'''

new_load = '''open(STATUS, "w", encoding="utf-8").write("")
payload = json.load(open(DATA, encoding="utf-8"))
rows = [row for row in (payload.get("rows") or []) if row.get("status") != "deleted"]
plan_rows = payload.get("plans") or []
log("mission %s rows %d target %s" % (
    (payload.get("mission") or {}).get("code"),
    len(rows),
    payload.get("target_center"),
))
'''
if old_load not in text:
    raise SystemExit("load block not found")
text = text.replace(old_load, new_load, 1)

text = text.replace(
    'if row.get("objType") == "flight_level" and axis_rect(bottom):',
    'if row.get("objType") in ("flight_level", "personnel_zone") and axis_rect(bottom):',
    1,
)

needle = '''        counts["slab"] += 1
        return
    for i in range(count):
'''
insert = '''        counts["slab"] += 1
        if row.get("objType") == "personnel_zone":
            cx = (min(xs) + max(xs)) * 0.5
            cy = (min(ys) + max(ys)) * 0.5
            spawn_label(
                "%s_%s_name" % (PREFIX, area_id),
                str(row.get("name") or "人物区域"),
                unreal.Vector(cx, cy, z_hi + 6000.0),
                6200.0,
                COLORS["personnel_zone"],
            )
            focus = (cx, cy, (z_lo + z_hi) * 0.5)
        return
    for i in range(count):
'''
if needle not in text:
    raise SystemExit("slab return block not found")
text = text.replace(needle, insert, 1)

text = text.replace(
    '"READY walls=%d slabs=%d caps=%d ribbons=%d points=%d labels=%d removed=%d saved=%s"',
    '"READY walls=%d slabs=%d caps=%d ribbons=%d points=%d labels=%d removed=%d saved=%s swan=1"',
    1,
)

dst.write_text(text, encoding="utf-8")
print("wrote", dst, "bytes", dst.stat().st_size)
