# -*- coding: utf-8 -*-
"""Clip GlobalBuildingAtlas footprints to Hefei and write a Cesium 3D Tiles white model."""
import json
import math
import re
import sqlite3
import sys
import struct
import time
from concurrent.futures import ThreadPoolExecutor
from io import BytesIO
from pathlib import Path

import mapbox_earcut as earcut
import numpy as np
import requests
from PIL import Image

SRC = Path(r"E:\GBA\src")
OUT = Path(r"E:\GBA\hefei_tiles")
DEM_DIR = Path(r"E:\GBA\dem")
DB = Path(r"E:\GBA\hefei.sqlite")
LOG = Path(r"E:\GBA\pipeline.log")

LON0, LAT0 = 116.65, 30.90
LON1, LAT1 = 118.00, 32.55
CELL = 0.05
R = 6378137.0
A = 6378137.0
F = 1.0 / 298.257223563
E2 = F * (2.0 - F)
ZDEM = 11

FEAT = re.compile(
    rb'"source": "([^"]+)", "id": "([^"]+)", "region": "([^"]+)" \}, '
    rb'"geometry": \{ "type": "Polygon", "coordinates": \[ \[ \[ '
    rb"([-0-9.]+), ([-0-9.]+) \](.*?)\] \]"
)
HEIGHT = re.compile(rb'"([^"]+)"\s*:\s*\{\s*"height"\s*:\s*(-?[0-9.eE+]+)')


def log(msg):
    line = time.strftime("%H:%M:%S ") + msg
    print(line, flush=True)
    with LOG.open("a", encoding="utf-8") as handle:
        handle.write(line + "\n")


def mercator_bbox():
    def conv(lon, lat):
        x = R * math.radians(lon)
        y = R * math.log(math.tan(math.pi * 0.25 + math.radians(lat) * 0.5))
        return x, y

    x0, y0 = conv(LON0, LAT0)
    x1, y1 = conv(LON1, LAT1)
    pad = 600.0
    return x0 - pad, y0 - pad, x1 + pad, y1 + pad


def geodetic_to_ecef(lon, lat, height):
    lon = np.radians(lon)
    lat = np.radians(lat)
    sl = np.sin(lat)
    cl = np.cos(lat)
    n = A / np.sqrt(1.0 - E2 * sl * sl)
    return np.stack(
        (
            (n + height) * cl * np.cos(lon),
            (n + height) * cl * np.sin(lon),
            (n * (1.0 - E2) + height) * sl,
        ),
        axis=-1,
    )


def _ring_from_match(match):
    first = np.array([float(match.group(4)), float(match.group(5))], dtype=np.float64)
    extra = np.fromstring(
        match.group(6).replace(b"[", b" ").replace(b"]", b" ").replace(b",", b" "),
        sep=" ",
    )
    if extra.size < 4 or extra.size % 2:
        return None
    xy = np.concatenate((first.reshape(1, 2), extra.reshape(-1, 2)), axis=0)
    if np.hypot(*(xy[0] - xy[-1])) < 0.05:
        xy = xy[:-1]
    if xy.shape[0] < 3:
        return None
    step = np.hypot(np.diff(xy[:, 0]), np.diff(xy[:, 1]))
    keep = np.concatenate(([True], step > 0.4))
    xy = xy[keep]
    if xy.shape[0] < 3:
        return None
    area = 0.5 * abs(np.dot(xy[:, 0], np.roll(xy[:, 1], -1)) - np.dot(xy[:, 1], np.roll(xy[:, 0], -1)))
    if area < 8.0 or area > 400000.0:
        return None
    if xy.shape[0] > 48:
        stride = int(math.ceil(xy.shape[0] / 48.0))
        xy = xy[::stride]
    lon = xy[:, 0] / R * 180.0 / math.pi
    lat = np.degrees(np.arctan(np.sinh(xy[:, 1] / R)))
    if lon.max() < LON0 or lon.min() > LON1 or lat.max() < LAT0 or lat.min() > LAT1:
        return None
    return np.column_stack((lon, lat)).astype(np.float32)


def scan_file(path, bbox, cur):
    x0, y0, x1, y1 = bbox
    overlap = 250000
    buf = b""
    seen = 0
    kept = 0
    batch = []
    with path.open("rb") as handle:
        while True:
            chunk = handle.read(16 * 1024 * 1024)
            buf += chunk
            eof = not chunk
            limit = len(buf) if eof else max(0, len(buf) - overlap)
            cut = limit
            for match in FEAT.finditer(buf):
                if match.end() > limit and not eof:
                    cut = match.start()
                    break
                seen += 1
                try:
                    mx = float(match.group(4))
                    my = float(match.group(5))
                except ValueError:
                    continue
                if not (x0 <= mx <= x1 and y0 <= my <= y1):
                    continue
                ring = _ring_from_match(match)
                if ring is None:
                    continue
                key = (match.group(1) + match.group(2) + match.group(3)).decode("ascii", "ignore")
                lon = float(ring[:, 0].mean())
                lat = float(ring[:, 1].mean())
                ix = int((lon - LON0) / CELL)
                iy = int((lat - LAT0) / CELL)
                batch.append((key, ix, iy, lon, lat, ring.tobytes()))
                kept += 1
                if len(batch) >= 5000:
                    cur.executemany(
                        "INSERT OR REPLACE INTO feat (k,ix,iy,lon,lat,h,xy) VALUES (?,?,?,?,?,NULL,?)",
                        batch,
                    )
                    batch.clear()
            if seen and seen % 500000 < 50:
                log("%s scanned %d kept %d" % (path.name, seen, kept))
            if eof:
                break
            if cut <= 0:
                cut = max(1, len(buf) // 2)
            buf = buf[cut:]
    if batch:
        cur.executemany(
            "INSERT OR REPLACE INTO feat (k,ix,iy,lon,lat,h,xy) VALUES (?,?,?,?,?,NULL,?)",
            batch,
        )
    return seen, kept


def load_footprints():
    if DB.exists():
        DB.unlink()
    conn = sqlite3.connect(DB)
    cur = conn.cursor()
    cur.execute("PRAGMA journal_mode=OFF")
    cur.execute("PRAGMA synchronous=OFF")
    cur.execute(
        """
        CREATE TABLE feat (
            k TEXT PRIMARY KEY,
            ix INTEGER,
            iy INTEGER,
            lon REAL,
            lat REAL,
            h REAL,
            xy BLOB
        )
        """
    )
    bbox = mercator_bbox()
    total_kept = 0
    for name in ("odbl.geojson", "polygon.geojson"):
        seen, kept = scan_file(SRC / name, bbox, cur)
        conn.commit()
        total_kept += kept
        log("after %s scanned %d kept %d" % (name, seen, kept))
    cur.execute("CREATE INDEX tile ON feat(ix, iy)")
    conn.commit()
    conn.close()
    log("footprints %d" % total_kept)


def attach_heights():
    conn = sqlite3.connect(DB)
    keys = {row[0] for row in conn.execute("SELECT k FROM feat")}
    log("match heights for %d" % len(keys))
    found = {}
    overlap = 200
    buf = b""
    path = SRC / "lod1.json"
    with path.open("rb") as handle:
        while True:
            chunk = handle.read(16 * 1024 * 1024)
            buf += chunk
            eof = not chunk
            limit = len(buf) if eof else max(0, len(buf) - overlap)
            cut = limit
            for match in HEIGHT.finditer(buf):
                if match.end() > limit and not eof:
                    cut = match.start()
                    break
                key = match.group(1).decode("ascii", "ignore")
                if key not in keys or key in found:
                    continue
                try:
                    found[key] = float(match.group(2))
                except ValueError:
                    continue
            if eof:
                break
            if cut <= 0:
                cut = max(1, len(buf) // 2)
            buf = buf[cut:]
    log("heights matched %d" % len(found))
    rows = [(height, key) for key, height in found.items()]
    for index in range(0, len(rows), 5000):
        conn.executemany("UPDATE feat SET h=? WHERE k=?", rows[index : index + 5000])
    conn.commit()
    conn.close()


def tile_xy(lon, lat, zoom):
    n = 2 ** zoom
    x = int((lon + 180.0) / 360.0 * n)
    latr = math.radians(max(-85.0, min(85.0, lat)))
    y = int((1.0 - math.log(math.tan(latr) + 1.0 / math.cos(latr)) / math.pi) / 2.0 * n)
    return x, y


def fetch_dem_tile(xy):
    x, y = xy
    dest = DEM_DIR / ("%d_%d_%d.png" % (ZDEM, x, y))
    if dest.exists() and dest.stat().st_size > 100:
        return
    url = "https://s3.amazonaws.com/elevation-tiles-prod/terrarium/%d/%d/%d.png" % (ZDEM, x, y)
    for _ in range(4):
        try:
            response = requests.get(url, timeout=(15, 40), headers={"User-Agent": "Mozilla/5.0"})
            response.raise_for_status()
            dest.write_bytes(response.content)
            return
        except Exception:
            time.sleep(1)
    log("dem missing %s" % dest.name)


def load_dem():
    DEM_DIR.mkdir(parents=True, exist_ok=True)
    x0, y_north = tile_xy(LON0, LAT1, ZDEM)
    x1, y_south = tile_xy(LON1, LAT0, ZDEM)
    jobs = [(x, y) for x in range(x0, x1 + 1) for y in range(y_north, y_south + 1)]
    log("dem tiles %d" % len(jobs))
    with ThreadPoolExecutor(max_workers=8) as pool:
        list(pool.map(fetch_dem_tile, jobs))
    cache = {}
    for x, y in jobs:
        path = DEM_DIR / ("%d_%d_%d.png" % (ZDEM, x, y))
        if not path.exists():
            continue
        image = np.asarray(Image.open(BytesIO(path.read_bytes())).convert("RGB"))
        cache[(x, y)] = image
    log("dem loaded %d" % len(cache))
    return cache


def sample_elev(cache, lon, lat):
    n = float(2 ** ZDEM)
    xf = (lon + 180.0) / 360.0 * n
    latr = math.radians(lat)
    yf = (1.0 - math.log(math.tan(latr) + 1.0 / math.cos(latr)) / math.pi) / 2.0 * n
    x = int(xf)
    y = int(yf)
    image = cache.get((x, y))
    if image is None:
        return 40.0
    px = min(255, int((xf - x) * 256.0))
    py = min(255, int((yf - y) * 256.0))
    red, green, blue = image[py, px]
    elev = float(red) * 256.0 + float(green) + float(blue) / 256.0 - 32768.0
    if elev < -500.0 or elev > 4000.0:
        return 40.0
    return elev


def building_height(value):
    if value is None or value < 0.0 or value > 500.0:
        return 8.0
    if value < 3.0:
        return 3.0
    return float(value)


def extrude(ring, z0, z1, rtc):
    count = ring.shape[0]
    area = float(np.dot(ring[:, 0], np.roll(ring[:, 1], -1)) - np.dot(ring[:, 1], np.roll(ring[:, 0], -1)))
    if abs(area) < 1e-14:
        return None
    if area < 0.0:
        ring = ring[::-1].copy()
    try:
        tris = earcut.triangulate_float64(
            np.ascontiguousarray(ring, dtype=np.float64),
            np.array([count], dtype=np.uint32),
        )
    except Exception:
        return None
    tris = np.asarray(tris, dtype=np.int64)
    if tris.size < 3:
        return None
    bottom = geodetic_to_ecef(ring[:, 0], ring[:, 1], np.full(count, z0)) - rtc
    top = geodetic_to_ecef(ring[:, 0], ring[:, 1], np.full(count, z1)) - rtc
    up = top[0] - bottom[0]
    up_norm = np.linalg.norm(up)
    if up_norm < 1e-6:
        return None
    up = up / up_norm
    roof_pos = top.astype(np.float32)
    roof_nrm = np.repeat(up.astype(np.float32)[None, :], count, axis=0)
    parts_pos = [roof_pos]
    parts_nrm = [roof_nrm]
    parts_idx = [tris.astype(np.uint32)]
    base = count
    for index in range(count):
        nxt = (index + 1) % count
        edge = top[nxt] - top[index]
        normal = np.cross(edge, up)
        length = np.linalg.norm(normal)
        if length < 1e-6:
            continue
        normal = (normal / length).astype(np.float32)
        quad = np.stack((bottom[index], bottom[nxt], top[nxt], top[index])).astype(np.float32)
        parts_pos.append(quad)
        parts_nrm.append(np.repeat(normal[None, :], 4, axis=0))
        parts_idx.append(np.array([base, base + 1, base + 2, base, base + 2, base + 3], dtype=np.uint32))
        base += 4
    if len(parts_pos) == 1:
        return None
    return np.concatenate(parts_pos), np.concatenate(parts_nrm), np.concatenate(parts_idx)


def pad_to(data, alignment, fill):
    extra = (alignment - (len(data) % alignment)) % alignment
    if extra:
        return data + bytes((fill,)) * extra
    return data


def pad8(data, fill):
    return pad_to(data, 8, fill)


def make_glb(positions, normals, indices):
    pos = np.ascontiguousarray(positions, dtype=np.float32)
    nrm = np.ascontiguousarray(normals, dtype=np.float32)
    idx = np.ascontiguousarray(indices, dtype=np.uint32)
    raw = pos.tobytes() + nrm.tobytes() + idx.tobytes()
    blob = pad_to(raw, 4, 0)
    gltf = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0}],
        "materials": [
            {
                "pbrMetallicRoughness": {
                    "baseColorFactor": [0.82, 0.84, 0.86, 1.0],
                    "metallicFactor": 0.0,
                    "roughnessFactor": 0.92,
                },
                "doubleSided": True,
            }
        ],
        "meshes": [
            {
                "primitives": [
                    {
                        "attributes": {"POSITION": 0, "NORMAL": 1},
                        "indices": 2,
                        "material": 0,
                        "mode": 4,
                    }
                ]
            }
        ],
        "buffers": [{"byteLength": len(blob)}],
        "bufferViews": [
            {"buffer": 0, "byteOffset": 0, "byteLength": int(pos.nbytes), "target": 34962},
            {"buffer": 0, "byteOffset": int(pos.nbytes), "byteLength": int(nrm.nbytes), "target": 34962},
            {
                "buffer": 0,
                "byteOffset": int(pos.nbytes + nrm.nbytes),
                "byteLength": int(idx.nbytes),
                "target": 34963,
            },
        ],
        "accessors": [
            {
                "bufferView": 0,
                "componentType": 5126,
                "count": int(pos.shape[0]),
                "type": "VEC3",
                "min": pos.min(0).tolist(),
                "max": pos.max(0).tolist(),
            },
            {"bufferView": 1, "componentType": 5126, "count": int(nrm.shape[0]), "type": "VEC3"},
            {"bufferView": 2, "componentType": 5125, "count": int(idx.size), "type": "SCALAR"},
        ],
    }
    header = pad8(json.dumps(gltf, separators=(",", ":")).encode("utf-8"), 32)
    total = 12 + 8 + len(header) + 8 + len(blob)
    return b"".join(
        (
            struct.pack("<4sII", b"glTF", 2, total),
            struct.pack("<I4s", len(header), b"JSON"),
            header,
            struct.pack("<I4s", len(blob), b"BIN\x00"),
            blob,
        )
    )


def make_b3dm(glb, rtc):
    feature = pad8(
        json.dumps(
            {"BATCH_LENGTH": 1, "RTC_CENTER": [float(v) for v in np.asarray(rtc).reshape(-1)]},
            separators=(",", ":"),
        ).encode("utf-8"),
        32,
    )
    total = 28 + len(feature) + len(glb)
    header = struct.pack("<4sIIIIII", b"b3dm", 1, total, len(feature), 0, 0, 0)
    return header + feature + glb


def write_tiles(cache):
    OUT.mkdir(parents=True, exist_ok=True)
    for old in OUT.glob("*.b3dm"):
        old.unlink()
    conn = sqlite3.connect(DB)
    groups = list(conn.execute("SELECT DISTINCT ix, iy FROM feat ORDER BY ix, iy"))
    children = []
    written = 0
    buildings = 0
    for ix, iy in groups:
        rows = list(conn.execute("SELECT lon, lat, h, xy FROM feat WHERE ix=? AND iy=?", (ix, iy)))
        center_lon = LON0 + (ix + 0.5) * CELL
        center_lat = LAT0 + (iy + 0.5) * CELL
        rtc = geodetic_to_ecef(center_lon, center_lat, 0.0).reshape(3)
        positions = []
        normals = []
        indices = []
        offset = 0
        min_h, max_h = 1e9, -1e9
        min_lon, min_lat, max_lon, max_lat = 180.0, 90.0, -180.0, -90.0
        for lon, lat, height, blob in rows:
            ring = np.frombuffer(blob, dtype=np.float32).reshape(-1, 2).astype(np.float64)
            z0 = sample_elev(cache, lon, lat)
            z1 = z0 + building_height(height)
            mesh = extrude(ring, z0, z1, rtc)
            if mesh is None:
                continue
            pos, nrm, idx = mesh
            positions.append(pos)
            normals.append(nrm)
            indices.append(idx + offset)
            offset += pos.shape[0]
            min_h = min(min_h, z0)
            max_h = max(max_h, z1)
            min_lon = min(min_lon, float(ring[:, 0].min()), lon)
            max_lon = max(max_lon, float(ring[:, 0].max()), lon)
            min_lat = min(min_lat, float(ring[:, 1].min()), lat)
            max_lat = max(max_lat, float(ring[:, 1].max()), lat)
            buildings += 1
        if not positions:
            continue
        name = "c_%d_%d.b3dm" % (ix, iy)
        glb = make_glb(np.concatenate(positions), np.concatenate(normals), np.concatenate(indices))
        (OUT / name).write_bytes(make_b3dm(glb, rtc))
        children.append(
            {
                "boundingVolume": {
                    "region": [
                        math.radians(min_lon),
                        math.radians(min_lat),
                        math.radians(max_lon),
                        math.radians(max_lat),
                        min_h - 5.0,
                        max_h + 5.0,
                    ]
                },
                "geometricError": 220,
                "content": {"uri": name},
            }
        )
        written += 1
        if written % 20 == 0:
            log("tiles %d buildings %d" % (written, buildings))
    conn.close()
    tileset = {
        "asset": {"version": "1.0", "gltfUpAxis": "Z"},
        "geometricError": 12000,
        "root": {
            "boundingVolume": {
                "region": [
                    math.radians(LON0),
                    math.radians(LAT0),
                    math.radians(LON1),
                    math.radians(LAT1),
                    0,
                    700,
                ]
            },
            "geometricError": 5000,
            "refine": "ADD",
            "children": children,
        },
    }
    (OUT / "tileset.json").write_text(json.dumps(tileset), encoding="utf-8")
    (OUT / "NOTICE.txt").write_text(
        "GlobalBuildingAtlas LoD1, Hefei clip.\n"
        "Zhu, Chen, Zhang, Shi, Wang, Earth Syst. Sci. Data, 17, 6647-6668, 2025.\n"
        "https://doi.org/10.5194/essd-17-6647-2025\n"
        "License: CC BY-NC 4.0. Non-commercial use only.\n"
        "Ground elevation: Mapzen Terrarium tiles.\n",
        encoding="utf-8",
    )
    log("TILES DONE %d tiles %d buildings" % (written, buildings))


def main():
    tiles_only = len(sys.argv) > 1 and sys.argv[1] == "tiles"
    if not tiles_only:
        for name in ("odbl.geojson", "polygon.geojson", "lod1.json"):
            path = SRC / name
            if not path.exists() or path.stat().st_size < 1000:
                raise SystemExit("missing " + name)
        load_footprints()
        attach_heights()
    cache = load_dem()
    write_tiles(cache)


if __name__ == "__main__":
    main()
