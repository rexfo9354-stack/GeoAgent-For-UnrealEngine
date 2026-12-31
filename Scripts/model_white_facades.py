# -*- coding: utf-8 -*-
"""Facades for the five extracted white masses.

house: two-storey punched openings and a door.
block: equal window grid on all four sides.
slab: balcony bays on the long faces, plain ends.
tower: vertical curtain wall, stone base, glass crown.
podium: storefront, canopy, and horizontal strip windows.
"""
import csv
import math
import os
import time
import traceback

import unreal

PREFIX = "ShushanWhite"
VOLUME_LABEL = "ShushanWhiteFacadePCG"
ASSET_DIR = "/Game/PCG/ShushanBuildings"
TABLE_PATH = ASSET_DIR + "/DT_ShushanWhiteFacades"
GRAPH_PATH = ASSET_DIR + "/PCG_ShushanWhiteFacades"
CUBE_PATH = "/Engine/BasicShapes/Cube"
CSV_PATH = r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\white_facade_rows.csv"
WALL_PATH = ASSET_DIR + "/M_ModWall"
GLASS_PATH = ASSET_DIR + "/M_ModGlass"
METAL_PATH = ASSET_DIR + "/M_ModMetal"
STONE_PATH = ASSET_DIR + "/M_ModStone"
ACCENT_PATH = ASSET_DIR + "/M_ModAccent"
COLUMNS = (
    "Name", "Transform", "Density", "BoundsMin", "BoundsMax", "Color", "Steepness", "Seed", "MetadataEntry",
)
WALL, GLASS, METAL, STONE, ACCENT = 1, 2, 3, 4, 5
IDENT = (0.0, 0.0, 0.0, 1.0)


def _log(text):
    unreal.log("SHUSHAN_FACADE " + text)


def _warn(text):
    unreal.log_warning("SHUSHAN_FACADE " + text)


def _actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _qnorm(q):
    x, y, z, w = q
    n = math.sqrt(x * x + y * y + z * z + w * w) or 1.0
    return (x / n, y / n, z / n, w / n)


def _qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return _qnorm((
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    ))


def _qrot(q, v):
    x, y, z, w = q
    vx, vy, vz = v
    tx = 2.0 * (y * vz - z * vy)
    ty = 2.0 * (z * vx - x * vz)
    tz = 2.0 * (x * vy - y * vx)
    return (
        vx + w * tx + (y * tz - z * ty),
        vy + w * ty + (z * tx - x * tz),
        vz + w * tz + (x * ty - y * tx),
    )


def _yaw():
    return (0.0, 0.0, math.sin(math.pi / 4.0), math.cos(math.pi / 4.0))


def _masses():
    found = []
    for actor in _actors().get_all_level_actors():
        label = actor.get_actor_label()
        if label.startswith(PREFIX + "_") and label.endswith("_Mass"):
            kind = label[len(PREFIX) + 1:-5]
            found.append((kind, actor))
    return found


class _Builder(object):
    def __init__(self, name, origin, quat, sx, sy, sz):
        self.name = name
        self.origin = origin
        self.quat = quat
        self.sx = sx
        self.sy = sy
        self.sz = sz
        self.hx = sx * 50.0
        self.hy = sy * 50.0
        self.hz = sz * 50.0
        facing = _qrot(quat, (0.0, 1.0, 0.0))
        self.front = 1.0 if facing[1] > 0.0 else -1.0
        self.parts = []
        self.used = set()
        self.yaw = _yaw()

    def add(self, name, x_cm, y_cm, z_cm, local_quat, scale, kind):
        unique = "%s_%s" % (self.name, name)
        serial = 2
        while unique in self.used:
            unique = "%s_%s_%d" % (self.name, name, serial)
            serial += 1
        self.used.add(unique)
        if self.front < 0.0:
            y_cm = -y_cm
            local_quat = (-local_quat[0], local_quat[1], local_quat[2], local_quat[3])
        ox, oy, oz = _qrot(self.quat, (x_cm, y_cm, z_cm))
        self.parts.append((
            unique,
            _qmul(self.quat, local_quat),
            (self.origin[0] + ox, self.origin[1] + oy, self.origin[2] + oz),
            scale,
            kind,
        ))

    def put(self, name, along_cm, out_cm, z_cm, scale, kind, along_x):
        if along_x:
            self.add(name, along_cm, out_cm, z_cm, IDENT, scale, kind)
        else:
            self.add(name, out_cm, along_cm, z_cm, self.yaw, scale, kind)

    def skin(self, sign, half_cm, thick_m, proud=10.0):
        return sign * (half_cm + proud - thick_m * 50.0)


def _opening(build, tag, along_cm, sign, half_cm, z_cm, width_m, height_m, along_x):
    glass_y = build.skin(sign, half_cm, 0.03, 1.0)
    build.put(tag, along_cm, glass_y, z_cm, (width_m * 0.9, 0.03, height_m * 0.9), GLASS, along_x)
    frame_y = build.skin(sign, half_cm, 0.08, 18.0)
    bar = 0.08
    half_w = width_m * 50.0
    half_h = height_m * 50.0
    build.put(tag + "_hd", along_cm, frame_y, z_cm + half_h - bar * 40.0, (width_m + 0.06, 0.1, bar), METAL, along_x)
    build.put(tag + "_sl", along_cm, frame_y, z_cm - half_h + bar * 30.0, (width_m + 0.18, 0.22, 0.07), STONE, along_x)
    build.put(tag + "_jl", along_cm - half_w + bar * 40.0, frame_y, z_cm, (bar, 0.1, height_m), METAL, along_x)
    build.put(tag + "_jr", along_cm + half_w - bar * 40.0, frame_y, z_cm, (bar, 0.1, height_m), METAL, along_x)
    panes = 3 if width_m >= 2.2 else (2 if width_m >= 1.35 else 1)
    for index in range(1, panes):
        shift = -half_w + index * width_m * 100.0 / panes
        build.put("%s_mu_%d" % (tag, index), along_cm + shift, frame_y, z_cm, (0.045, 0.07, height_m - 0.16), METAL, along_x)


def _balcony(build, tag, along_cm, sign, half_cm, z_cm, width_m, along_x):
    depth = 0.92
    deck_w = width_m * 0.8
    build.put(
        tag + "_deck",
        along_cm,
        sign * (half_cm + 14.0 + depth * 50.0),
        z_cm,
        (deck_w, depth, 0.1),
        ACCENT,
        along_x,
    )
    front_y = sign * (half_cm + 14.0 + depth * 100.0 - 5.0)
    build.put(tag + "_rail", along_cm, front_y, z_cm + 96.0, (deck_w, 0.045, 0.05), METAL, along_x)
    build.put(tag + "_panel", along_cm, front_y, z_cm + 50.0, (deck_w * 0.92, 0.02, 0.78), GLASS, along_x)
    side = deck_w * 50.0 - 4.0
    mid_y = sign * (half_cm + 14.0 + depth * 50.0)
    for index, side_sign in enumerate((-1.0, 1.0)):
        build.put("%s_side_%d" % (tag, index), along_cm + side_sign * side, mid_y, z_cm + 96.0, (0.045, depth, 0.05), METAL, along_x)
        build.put("%s_post_%d" % (tag, index), along_cm + side_sign * side, front_y, z_cm + 48.0, (0.06, 0.06, 0.96), METAL, along_x)


def _grid(build, tag, sign, along_x, length_m, half_cm, z0, floors, floor_m, bays, balconies=False, skip=None):
    thick = 0.16
    face = build.skin(sign, half_cm, thick)
    bay = length_m / float(bays)
    pier = min(0.32, bay * 0.14)
    win = max(0.55, bay - pier)
    total_h = floors * floor_m
    mid_z = z0 + total_h * 50.0
    for index in range(bays + 1):
        along = (-length_m * 0.5 + index * bay) * 100.0
        build.put("%s_pier_%d" % (tag, index), along, face, mid_z, (pier, thick, total_h), METAL, along_x)
    band_h = max(0.42, floor_m * 0.28)
    glass_h = max(0.7, floor_m - band_h)
    skipped = skip or set()
    for floor in range(floors):
        base = z0 + floor * floor_m * 100.0
        build.put(
            "%s_band_%d" % (tag, floor),
            0.0,
            face,
            base + band_h * 42.0,
            (length_m, thick, band_h * 0.72),
            STONE if floor == 0 else WALL,
            along_x,
        )
        glass_z = base + band_h * 100.0 + glass_h * 50.0
        for bay_index in range(bays):
            if (floor, bay_index) in skipped:
                continue
            along = (-length_m * 0.5 + (bay_index + 0.5) * bay) * 100.0
            _opening(
                build,
                "%s_win_%d_%d" % (tag, floor, bay_index),
                along,
                sign,
                half_cm,
                glass_z,
                win * 0.9,
                glass_h * 0.88,
                along_x,
            )
            if balconies and floor > 0:
                _balcony(build, "%s_bal_%d_%d" % (tag, floor, bay_index), along, sign, half_cm, base + 10.0, win, along_x)


def _parapet(build, height_m):
    z = build.hz + height_m * 50.0
    build.put("para_f", 0.0, build.skin(1.0, build.hy, 0.16), z, (build.sx, 0.16, height_m), STONE, True)
    build.put("para_b", 0.0, build.skin(-1.0, build.hy, 0.16), z, (build.sx, 0.16, height_m), STONE, True)
    build.put("para_l", 0.0, build.skin(-1.0, build.hx, 0.16), z, (build.sy, 0.16, height_m), STONE, False)
    build.put("para_r", 0.0, build.skin(1.0, build.hx, 0.16), z, (build.sy, 0.16, height_m), STONE, False)


def _plinth(build, height_m):
    z = -build.hz + height_m * 50.0
    for tag, sign, along, length, half in (
        ("f", 1.0, True, build.sx, build.hy),
        ("b", -1.0, True, build.sx, build.hy),
        ("l", -1.0, False, build.sy, build.hx),
        ("r", 1.0, False, build.sy, build.hx),
    ):
        build.put("plinth_" + tag, 0.0, build.skin(sign, half, 0.24, 20.0), z, (length + 0.2, 0.24, height_m), STONE, along)


def _story_plates(build, levels_cm, thick=0.26, overhang=0.42):
    last = len(levels_cm) - 1
    span_x = build.sx + overhang * 2.0
    span_y = build.sy + overhang * 2.0
    for index, level in enumerate(levels_cm):
        if index == 0:
            z = level + thick * 50.0
        elif index == last:
            z = level - thick * 50.0
        else:
            z = level - 16.0
        build.add("plate_%d" % index, 0.0, 0.0, z, IDENT, (span_x, span_y, thick), ACCENT)


def _level_marks(z0, floors, floor_m):
    return [z0 + index * floor_m * 100.0 for index in range(floors + 1)]


def _corners(build):
    for index, (sx, sy) in enumerate(((1.0, 1.0), (1.0, -1.0), (-1.0, 1.0), (-1.0, -1.0))):
        build.add(
            "corner_%d" % index,
            sx * (build.hx - 16.0),
            sy * (build.hy - 16.0),
            0.0,
            IDENT,
            (0.36, 0.36, build.sz + 0.15),
            STONE,
        )


def _house(build):
    floors, floor_m = 2, build.sz / 2.0
    z0 = -build.hz
    _grid(build, "front", 1.0, True, build.sx, build.hy, z0, floors, floor_m, 3, False, {(0, 1)})
    _grid(build, "back", -1.0, True, build.sx, build.hy, z0, floors, floor_m, 3, False)
    _grid(build, "left", -1.0, False, build.sy, build.hx, z0, floors, floor_m, 2, False)
    _grid(build, "right", 1.0, False, build.sy, build.hx, z0, floors, floor_m, 2, False)
    door_h = min(2.55, floor_m * 0.86)
    door_z = z0 + door_h * 50.0
    frame_y = build.skin(1.0, build.hy, 0.08, 20.0)
    build.put("door", 0.0, build.skin(1.0, build.hy, 0.04, 8.0), door_z, (1.15, 0.04, door_h), GLASS, True)
    build.put("door_jl", -62.0, frame_y, door_z, (0.1, 0.12, door_h + 0.12), STONE, True)
    build.put("door_jr", 62.0, frame_y, door_z, (0.1, 0.12, door_h + 0.12), STONE, True)
    build.put("door_hd", 0.0, frame_y, z0 + door_h * 100.0 + 6.0, (1.5, 0.14, 0.12), STONE, True)
    for index, shift in enumerate((-98.0, 98.0)):
        build.put("sidelight_%d" % index, shift, build.skin(1.0, build.hy, 0.03, 6.0), door_z + 8.0, (0.42, 0.03, door_h * 0.72), GLASS, True)
    build.put("transom", 0.0, build.skin(1.0, build.hy, 0.03, 6.0), z0 + door_h * 100.0 + 28.0, (2.15, 0.03, 0.38), GLASS, True)
    canopy_z = z0 + door_h * 100.0 + 58.0
    build.put("door_canopy", 0.0, build.skin(1.0, build.hy, 0.85, 62.0), canopy_z, (2.6, 0.85, 0.07), METAL, True)
    build.put("canopy_edge", 0.0, build.skin(1.0, build.hy, 0.06, 100.0), canopy_z - 6.0, (2.6, 0.06, 0.1), METAL, True)
    for index, shift in enumerate((-110.0, 110.0)):
        build.put("bracket_%d" % index, shift, build.skin(1.0, build.hy, 0.4, 40.0), canopy_z - 18.0, (0.06, 0.55, 0.28), METAL, True)
    build.put("step_0", 0.0, build.skin(1.0, build.hy, 0.42, 48.0), z0 + 8.0, (2.3, 0.42, 0.16), STONE, True)
    build.put("step_1", 0.0, build.skin(1.0, build.hy, 0.28, 28.0), z0 + 22.0, (1.9, 0.28, 0.14), STONE, True)
    belt_z = z0 + floor_m * 100.0
    build.put("belt_f", 0.0, build.skin(1.0, build.hy, 0.12, 22.0), belt_z, (build.sx + 0.1, 0.16, 0.16), STONE, True)
    build.put("belt_b", 0.0, build.skin(-1.0, build.hy, 0.12, 22.0), belt_z, (build.sx + 0.1, 0.16, 0.16), STONE, True)
    _plinth(build, 0.48)
    _corners(build)
    _story_plates(build, _level_marks(z0, floors, floor_m))
    _parapet(build, 0.42)


def _block(build):
    floors = max(8, int(round(build.sz / 3.0)))
    floor_m = build.sz / floors
    bays_x = max(3, int(round(build.sx / 4.2)))
    bays_y = max(3, int(round(build.sy / 4.2)))
    z0 = -build.hz
    _grid(build, "front", 1.0, True, build.sx, build.hy, z0, floors, floor_m, bays_x, True)
    _grid(build, "back", -1.0, True, build.sx, build.hy, z0, floors, floor_m, bays_x, False)
    _grid(build, "left", -1.0, False, build.sy, build.hx, z0, floors, floor_m, bays_y, False)
    _grid(build, "right", 1.0, False, build.sy, build.hx, z0, floors, floor_m, bays_y, False)
    _plinth(build, 0.7)
    _corners(build)
    _story_plates(build, _level_marks(z0, floors, floor_m))
    _parapet(build, 0.8)


def _slab(build):
    floors = max(4, int(round(build.sz / 3.0)))
    floor_m = build.sz / floors
    long_bays = max(6, int(round(build.sx / 3.4)))
    end_bays = max(2, int(round(build.sy / 4.5)))
    z0 = -build.hz
    _grid(build, "front", 1.0, True, build.sx, build.hy, z0, floors, floor_m, long_bays, True)
    _grid(build, "back", -1.0, True, build.sx, build.hy, z0, floors, floor_m, long_bays, True)
    _grid(build, "left", -1.0, False, build.sy, build.hx, z0, floors, floor_m, end_bays, False)
    _grid(build, "right", 1.0, False, build.sy, build.hx, z0, floors, floor_m, end_bays, False)
    _plinth(build, 0.55)
    _corners(build)
    _story_plates(build, _level_marks(z0, floors, floor_m))
    _parapet(build, 0.7)


def _tower(build):
    base_h = min(8.0, build.sz * 0.08)
    crown_h = min(12.0, build.sz * 0.08)
    shaft_h = build.sz - base_h - crown_h
    z0 = -build.hz
    for sign, tag, along, length, half in (
        (1.0, "f", True, build.sx, build.hy),
        (-1.0, "b", True, build.sx, build.hy),
    ):
        face = build.skin(sign, half, 0.18)
        build.put(tag + "_base", 0.0, face, z0 + base_h * 50.0, (length, 0.18, base_h), STONE, along)
        glass = build.skin(sign, half, 0.04, 3.0)
        build.put(
            tag + "_shaft",
            0.0,
            glass,
            z0 + base_h * 100.0 + shaft_h * 50.0,
            (length * 0.96, 0.04, shaft_h * 0.98),
            GLASS,
            along,
        )
        bays = max(4, int(round(length / 2.6)))
        bay = length / float(bays)
        for index in range(bays + 1):
            along_cm = (-length * 0.5 + index * bay) * 100.0
            build.put(
                "%s_fin_%d" % (tag, index),
                along_cm,
                build.skin(sign, half, 0.1, 16.0),
                z0 + base_h * 100.0 + shaft_h * 50.0,
                (0.12, 0.28, shaft_h),
                METAL,
                along,
            )
        floors = max(8, int(round(shaft_h / 4.0)))
        for index in range(floors):
            z = z0 + base_h * 100.0 + (index + 1) * shaft_h * 100.0 / float(floors)
            build.put("%s_belt_%d" % (tag, index), 0.0, face, z, (length, 0.2, 0.22), METAL, along)
            if index % 4 == 3:
                build.put("%s_accent_%d" % (tag, index), 0.0, build.skin(sign, half, 0.08, 22.0), z, (length, 0.1, 0.1), ACCENT, along)
        for index in range(bays):
            along_cm = (-length * 0.5 + (index + 0.5) * bay) * 100.0
            build.put(
                "%s_mull_%d" % (tag, index),
                along_cm,
                build.skin(sign, half, 0.05, 10.0),
                z0 + base_h * 100.0 + shaft_h * 50.0,
                (0.05, 0.06, shaft_h * 0.98),
                METAL,
                along,
            )
    for sign, tag in ((-1.0, "l"), (1.0, "r")):
        face = build.skin(sign, build.hx, 0.2)
        panel = max(0.8, (build.sy - 2.0) * 0.5)
        shift = (1.0 + panel * 0.5) * 100.0
        for side, side_sign in enumerate((-1.0, 1.0)):
            build.put("%s_panel_%d" % (tag, side), side_sign * shift, face, 0.0, (panel, 0.2, build.sz), STONE, False)
        floors = max(8, int(round(shaft_h / 4.2)))
        win_h = shaft_h / float(floors) * 0.62
        for index in range(floors):
            z = z0 + base_h * 100.0 + (index + 0.55) * shaft_h * 100.0 / float(floors)
            _opening(build, "%s_win_%d" % (tag, index), 0.0, sign, build.hx, z, 1.35, win_h, False)
    entry_h = min(5.2, base_h * 0.72)
    entry_z = z0 + entry_h * 50.0
    build.put("entry", 0.0, build.skin(1.0, build.hy, 0.05, 30.0), entry_z, (3.4, 0.05, entry_h), GLASS, True)
    for index, shift in enumerate((-210.0, 210.0)):
        build.put("entry_side_%d" % index, shift, build.skin(1.0, build.hy, 0.04, 26.0), entry_z + 20.0, (0.7, 0.04, entry_h * 0.7), GLASS, True)
        build.put("entry_jamb_%d" % index, shift * 0.62, build.skin(1.0, build.hy, 0.1, 34.0), entry_z, (0.12, 0.16, entry_h + 0.2), METAL, True)
    build.put("entry_head", 0.0, build.skin(1.0, build.hy, 0.12, 34.0), z0 + entry_h * 100.0 + 8.0, (4.6, 0.18, 0.16), METAL, True)
    build.put("entry_canopy", 0.0, build.skin(1.0, build.hy, 1.5, 90.0), z0 + entry_h * 100.0 + 28.0, (6.2, 1.5, 0.08), METAL, True)
    for index, shift in enumerate((-240.0, 0.0, 240.0)):
        build.put("entry_rib_%d" % index, shift, build.skin(1.0, build.hy, 0.7, 70.0), z0 + entry_h * 100.0 + 8.0, (0.08, 1.2, 0.22), METAL, True)
    tower_floors = max(8, int(round(build.sz / 4.0)))
    _story_plates(build, _level_marks(z0, tower_floors, build.sz / tower_floors), overhang=0.28)
    crown_z = build.hz - crown_h * 50.0
    build.add("crown", 0.0, 0.0, crown_z, IDENT, (build.sx * 0.84, build.sy * 0.84, crown_h * 0.92), GLASS)
    build.add("crown_cap", 0.0, 0.0, build.hz + 8.0, IDENT, (build.sx * 0.9, build.sy * 0.9, 0.14), METAL)
    for index, (sx, sy) in enumerate(((1.0, 1.0), (1.0, -1.0), (-1.0, 1.0), (-1.0, -1.0))):
        build.add(
            "crown_post_%d" % index,
            sx * build.hx * 0.78,
            sy * build.hy * 0.78,
            crown_z,
            IDENT,
            (0.16, 0.16, crown_h),
            METAL,
        )


def _podium(build):
    ground_h = min(4.6, build.sz * 0.4)
    upper = build.sz - ground_h
    floors = 2 if upper >= 5.0 else 1
    floor_m = upper / floors
    z0 = -build.hz

    def retail(tag, sign, along_x, length, half):
        bays = max(3, int(round(length / 8.0)))
        bay = length / float(bays)
        pier = 0.55
        face = build.skin(sign, half, 0.16)
        for index in range(bays + 1):
            along = (-length * 0.5 + index * bay) * 100.0
            build.put(
                "%s_pier_%d" % (tag, index),
                along,
                build.skin(sign, half, 0.4, 18.0),
                0.0,
                (pier, 0.45, build.sz),
                STONE,
                along_x,
            )
        for index in range(bays):
            along = (-length * 0.5 + (index + 0.5) * bay) * 100.0
            win = max(1.2, bay - pier)
            shop_h = ground_h * 0.78
            _opening(build, "%s_shop_%d" % (tag, index), along, sign, half, z0 + shop_h * 50.0 + 20.0, win * 0.88, shop_h, along_x)
            build.put(
                "%s_door_%d" % (tag, index),
                along,
                build.skin(sign, half, 0.04, 24.0),
                z0 + 1.15 * 100.0,
                (1.05, 0.04, 2.3),
                GLASS,
                along_x,
            )
            for floor in range(floors):
                base = z0 + ground_h * 100.0 + floor * floor_m * 100.0
                _opening(
                    build,
                    "%s_strip_%d_%d" % (tag, floor, index),
                    along,
                    sign,
                    half,
                    base + floor_m * 58.0,
                    win * 0.86,
                    floor_m * 0.4,
                    along_x,
                )
                build.put(
                    "%s_panel_%d_%d" % (tag, floor, index),
                    along,
                    face,
                    base + floor_m * 16.0,
                    (win * 0.9, 0.16, floor_m * 0.22),
                    WALL,
                    along_x,
                )
        canopy_z = z0 + ground_h * 100.0 + 8.0
        build.put(tag + "_canopy", 0.0, sign * (half + 16.0 + 90.0), canopy_z, (length + 0.5, 1.8, 0.08), METAL, along_x)
        build.put(tag + "_canopy_edge", 0.0, sign * (half + 16.0 + 176.0), canopy_z - 8.0, (length + 0.5, 0.08, 0.12), METAL, along_x)
        build.put(tag + "_sign", 0.0, build.skin(sign, half, 0.06, 22.0), canopy_z - 28.0, (length * 0.96, 0.06, 0.42), ACCENT, along_x)
        for index in range(bays + 1):
            along = (-length * 0.5 + index * bay) * 100.0
            build.put("%s_rib_%d" % (tag, index), along, sign * (half + 16.0 + 80.0), canopy_z - 16.0, (0.08, 1.4, 0.18), METAL, along_x)

    retail("front", 1.0, True, build.sx, build.hy)
    retail("back", -1.0, True, build.sx, build.hy)
    retail("left", -1.0, False, build.sy, build.hx)
    retail("right", 1.0, False, build.sy, build.hx)
    levels = [z0, z0 + ground_h * 100.0]
    cursor = ground_h
    for _floor in range(1, floors):
        cursor += floor_m
        levels.append(z0 + cursor * 100.0)
    levels.append(z0 + build.sz * 100.0)
    _story_plates(build, levels, overhang=0.55)
    _plinth(build, 0.35)
    _parapet(build, 0.9)


BUILDERS = {
    "house": _house,
    "block": _block,
    "slab": _slab,
    "tower": _tower,
    "podium": _podium,
}


def _write_csv(parts):
    os.makedirs(os.path.dirname(CSV_PATH), exist_ok=True)
    with open(CSV_PATH, "w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(COLUMNS)
        for name, rot, loc, scale, kind in parts:
            writer.writerow((
                name,
                "(Rotation=(X=%.7f,Y=%.7f,Z=%.7f,W=%.7f),Translation=(X=%.3f,Y=%.3f,Z=%.3f),Scale3D=(X=%.5f,Y=%.5f,Z=%.5f))"
                % (rot[0], rot[1], rot[2], rot[3], loc[0], loc[1], loc[2], scale[0], scale[1], scale[2]),
                "1.0",
                "(X=-1.000000,Y=-1.000000,Z=-1.000000)",
                "(X=1.000000,Y=1.000000,Z=1.000000)",
                "(X=1.000000,Y=1.000000,Z=1.000000,W=1.000000)",
                "0.5",
                str(int(kind)),
                "-1",
            ))


def _row_count(table):
    library = unreal.DataTableFunctionLibrary
    if hasattr(library, "get_data_table_row_names"):
        return len(library.get_data_table_row_names(table))
    return -1


def _import_table():
    if unreal.EditorAssetLibrary.does_asset_exist(TABLE_PATH):
        unreal.EditorAssetLibrary.delete_asset(TABLE_PATH)
    unreal.EditorAssetLibrary.make_directory(ASSET_DIR)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", CSV_PATH)
    task.set_editor_property("destination_path", ASSET_DIR)
    task.set_editor_property("destination_name", "DT_ShushanWhiteFacades")
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    factory = unreal.CSVImportFactory()
    settings = factory.get_editor_property("automated_import_settings")
    settings.set_editor_property("import_row_struct", unreal.PCGPoint.static_struct())
    settings.set_editor_property("import_type", unreal.CSVImportType.ECSV_DATA_TABLE)
    factory.set_editor_property("automated_import_settings", settings)
    task.set_editor_property("factory", factory)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    table = unreal.EditorAssetLibrary.load_asset(TABLE_PATH)
    if table is None or _row_count(table) <= 0:
        raise RuntimeError("facade table import failed")
    unreal.EditorAssetLibrary.save_loaded_asset(table)
    return table


def _add_node(graph, settings_class):
    result = graph.add_node_of_type(settings_class)
    if isinstance(result, tuple):
        return result[0], result[1] if len(result) > 1 else None
    return result, None


def _surface(asset_name, path, color, roughness):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        found = unreal.EditorAssetLibrary.load_asset(path)
        if found is not None:
            return found
    unreal.EditorAssetLibrary.make_directory(ASSET_DIR)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        asset_name, ASSET_DIR, unreal.Material, unreal.MaterialFactoryNew()
    )
    try:
        material.set_editor_property("two_sided", True)
    except Exception:
        pass
    library = unreal.MaterialEditingLibrary
    base = library.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -300, 0)
    base.set_editor_property("constant", unreal.LinearColor(color[0], color[1], color[2], 1.0))
    library.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = library.create_material_expression(material, unreal.MaterialExpressionConstant, -300, 160)
    rough.set_editor_property("r", roughness)
    library.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    library.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    return material


def _build_graph(table, materials):
    if unreal.EditorAssetLibrary.does_asset_exist(GRAPH_PATH):
        unreal.EditorAssetLibrary.delete_asset(GRAPH_PATH)
    graph = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "PCG_ShushanWhiteFacades", ASSET_DIR, unreal.PCGGraph, unreal.PCGGraphFactory()
    )
    source, source_settings = _add_node(graph, unreal.PCGLoadDataTableSettings)
    source_settings.set_editor_property("data_table", table)
    transfer, transfer_settings = _add_node(graph, unreal.PCGAttributeTransferSettings)
    helpers = unreal.PCGAttributePropertySelectorBlueprintHelpers
    source_base = helpers.set_attribute_name(unreal.PCGAttributePropertyInputSelector(), unreal.Name("Transform"))
    source_selector = unreal.PCGAttributePropertyInputSelector()
    source_selector.import_text(source_base.export_text())
    target_base = helpers.set_point_property(unreal.PCGAttributePropertyOutputSelector(), unreal.PCGPointProperties.TRANSFORM)
    target_selector = unreal.PCGAttributePropertyOutputSelector()
    target_selector.import_text(target_base.export_text())
    transfer_settings.set_editor_property("source_attribute_property", source_selector)
    transfer_settings.set_editor_property("target_attribute_property", target_selector)
    output = graph.get_output_node()
    graph.remove_edge(graph.get_input_node(), "Out", output, "Out")
    graph.add_edge(source, "Out", transfer, "Source")
    graph.add_edge(source, "Out", transfer, "Target")
    for seed, material in materials:
        point_filter, filter_settings = _add_node(graph, unreal.PCGPointFilterSettings)
        filter_settings.set_editor_property("operator", unreal.PCGPointFilterOperator.EQUAL)
        helpers = unreal.PCGAttributePropertySelectorBlueprintHelpers
        base = helpers.set_attribute_name(unreal.PCGAttributePropertyInputSelector(), unreal.Name("Seed"))
        selector = unreal.PCGAttributePropertyInputSelector()
        selector.import_text(base.export_text())
        filter_settings.set_editor_property("target_attribute", selector)
        try:
            filter_settings.set_editor_property("use_constant_threshold", True)
        except Exception:
            filter_settings.set_editor_property("b_use_constant_threshold", True)
        constant = unreal.PCGMetadataTypesConstantStruct()
        constant.set_editor_property("type", unreal.PCGMetadataTypes.INTEGER32)
        constant.set_editor_property("int32_value", int(seed))
        filter_settings.set_editor_property("attribute_types", constant)
        graph.add_edge(transfer, "Out", point_filter, "In")
        spawner, spawner_settings = _add_node(graph, unreal.PCGStaticMeshSpawnerSettings)
        spawner_settings.set_mesh_selector_type(unreal.PCGMeshSelectorWeighted)
        mesh = unreal.EditorAssetLibrary.load_asset(CUBE_PATH)
        descriptor = unreal.SoftISMComponentDescriptor()
        descriptor.set_editor_property("static_mesh", mesh)
        descriptor.set_editor_property("override_materials", [material])
        try:
            descriptor.set_editor_property("cast_shadow", False)
        except Exception:
            pass
        entry = unreal.PCGMeshSelectorWeightedEntry()
        entry.set_editor_property("descriptor", descriptor)
        entry.set_editor_property("weight", 1)
        selector = spawner_settings.get_editor_property("mesh_selector_parameters")
        selector.set_editor_property("mesh_entries", [entry])
        graph.add_edge(point_filter, "InsideFilter", spawner, "In")
        graph.add_edge(spawner, "Out", output, "Out")
    unreal.EditorAssetLibrary.save_loaded_asset(graph)
    return graph


def _spawn_volume(graph, origin):
    existing = None
    for actor in _actors().get_all_level_actors():
        if actor.get_actor_label() == VOLUME_LABEL:
            existing = actor
            break
    rotation = unreal.Rotator()
    if existing is None or existing.get_class().get_name() != "PCGVolume":
        if existing is not None:
            _actors().destroy_actor(existing)
        existing = _actors().spawn_actor_from_class(
            unreal.PCGVolume, unreal.Vector(origin[0], origin[1], origin[2]), rotation
        )
        existing.set_actor_label(VOLUME_LABEL)
    else:
        try:
            existing.detach_from_actor(
                unreal.DetachmentRule.KEEP_WORLD,
                unreal.DetachmentRule.KEEP_WORLD,
                unreal.DetachmentRule.KEEP_WORLD,
            )
        except Exception:
            pass
        existing.set_actor_location(unreal.Vector(origin[0], origin[1], origin[2]), False, False)
    existing.set_actor_scale3d(unreal.Vector(1.0, 1.0, 1.0))
    try:
        existing.set_folder_path("PCG")
    except Exception:
        pass
    existing.set_actor_enable_collision(False)
    component = existing.get_editor_property("pcg_component")
    try:
        component.set_editor_property("is_component_partitioned", False)
    except Exception:
        pass
    try:
        component.set_editor_property("activated", True)
    except Exception:
        pass
    component.set_graph(graph)
    try:
        component.set_editor_property("generation_trigger", unreal.PCGComponentGenerationTrigger.GENERATE_ON_DEMAND)
    except Exception:
        pass
    component.generate_local(True)
    return existing


def _instance_count(actor):
    total = 0
    seen = set()
    for comp in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
        path = comp.get_path_name()
        if path in seen:
            continue
        seen.add(path)
        total += int(comp.get_instance_count())
    return total


def _hide_masses():
    for _kind, actor in _masses():
        try:
            actor.static_mesh_component.set_static_mesh(None)
        except Exception as exc:
            _warn("hide %s" % exc)


def _frame(origin, quat, span_cm):
    forward = _qrot(quat, (0.0, 1.0, 0.0))
    if forward[1] < 0.0:
        forward = (-forward[0], -forward[1], -forward[2])
    distance = 6200.0
    target = unreal.Vector(origin[0], origin[1], origin[2] + 900.0)
    camera = unreal.Vector(
        origin[0] + forward[0] * distance,
        origin[1] + forward[1] * distance,
        origin[2] + 1600.0,
    )
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    editor.set_level_viewport_camera_info(camera, unreal.MathLibrary.find_look_at_rotation(camera, target))


def _unregister():
    handle = getattr(unreal, "_shushan_facade_handle", None)
    if not handle:
        return
    unregister = getattr(unreal, "unregister_slate_post_tick_callback", None)
    if unregister is None:
        import _unreal_slate
        unregister = _unreal_slate.unregister_slate_post_tick_callback
    try:
        unregister(handle)
    except Exception:
        pass
    unreal._shushan_facade_handle = None


def _on_tick(_delta):
    actor = getattr(unreal, "_shushan_facade_actor", None)
    started = getattr(unreal, "_shushan_facade_started", None)
    expected = getattr(unreal, "_shushan_facade_expected", 0)
    if actor is None or started is None:
        return
    frame = getattr(unreal, "_shushan_facade_frame", 0) + 1
    unreal._shushan_facade_frame = frame
    if frame % 8 != 0:
        return
    try:
        count = _instance_count(actor)
    except Exception as exc:
        _log("FAILED count %s" % exc)
        _unregister()
        return
    if count == expected and expected > 0:
        try:
            for comp in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
                try:
                    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                except Exception:
                    pass
            component = actor.get_editor_property("pcg_component")
            try:
                component.set_editor_property("regenerate_in_editor", False)
            except Exception:
                pass
            _hide_masses()
            _frame(
                getattr(unreal, "_shushan_facade_origin"),
                getattr(unreal, "_shushan_facade_quat"),
                getattr(unreal, "_shushan_facade_span"),
            )
            unreal.EditorLevelLibrary.save_current_level()
            _log("READY parts %d" % count)
        except Exception as exc:
            _log("FAILED finish %s\n%s" % (exc, traceback.format_exc()))
        _unregister()
        return
    if time.time() - started > 120.0:
        _log("FAILED instances %d expected %d" % (count, expected))
        _unregister()


def setup():
    masses = _masses()
    if len(masses) < 5:
        raise RuntimeError("white masses missing, found %d" % len(masses))
    parts = []
    counts = []
    origin = None
    quat = None
    min_x = None
    max_x = None
    centroid = [0.0, 0.0, 0.0]
    used = 0
    for kind, actor in masses:
        builder_fn = BUILDERS.get(kind)
        if builder_fn is None:
            _warn("skip %s" % kind)
            continue
        xform = actor.get_actor_transform()
        loc = (xform.translation.x, xform.translation.y, xform.translation.z)
        rotation = xform.rotation
        quat = _qnorm((rotation.x, rotation.y, rotation.z, rotation.w))
        scale = xform.scale3d
        build = _Builder(kind, loc, quat, abs(scale.x), abs(scale.y), abs(scale.z))
        builder_fn(build)
        parts.extend(build.parts)
        counts.append("%s %d" % (kind, len(build.parts)))
        if origin is None:
            origin = loc
        used += 1
        centroid[0] += loc[0]
        centroid[1] += loc[1]
        centroid[2] += loc[2]
        min_x = loc[0] if min_x is None else min(min_x, loc[0])
        max_x = loc[0] if max_x is None else max(max_x, loc[0])
    _log("parts %d (%s)" % (len(parts), ", ".join(counts)))
    _write_csv(parts)
    table = _import_table()
    materials = (
        (WALL, _surface("M_ModWall", WALL_PATH, (0.78, 0.78, 0.76), 0.8)),
        (GLASS, _surface("M_ModGlass", GLASS_PATH, (0.45, 0.62, 0.7), 0.15)),
        (METAL, _surface("M_ModMetal", METAL_PATH, (0.22, 0.24, 0.26), 0.35)),
        (STONE, _surface("M_ModStone", STONE_PATH, (0.55, 0.54, 0.5), 0.9)),
        (ACCENT, _surface("M_ModAccent", ACCENT_PATH, (0.7, 0.68, 0.62), 0.75)),
    )
    graph = _build_graph(table, materials)
    volume = _spawn_volume(graph, origin)
    unreal._shushan_facade_actor = volume
    unreal._shushan_facade_started = time.time()
    unreal._shushan_facade_expected = len(parts)
    unreal._shushan_facade_origin = (centroid[0] / used, centroid[1] / used, centroid[2] / used)
    unreal._shushan_facade_quat = quat
    unreal._shushan_facade_span = abs(max_x - min_x) + 8000.0
    unreal._shushan_facade_frame = 0
    register = getattr(unreal, "register_slate_post_tick_callback", None)
    if register is None:
        import _unreal_slate
        register = _unreal_slate.register_slate_post_tick_callback
    unreal._shushan_facade_handle = register(_on_tick)
    _log("generating %d" % len(parts))


setup()
