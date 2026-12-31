# -*- coding: utf-8 -*-
"""
CBG 单栋建筑摘取验证脚本（纯标准库，无第三方依赖）

流程：b3dm 解析 -> ECEF->ENU 变换 -> 顶点量化 union-find 连通域聚类
      -> 大簇 2D 足迹栅格化 + 密度感知 DBSCAN 二次分割
      -> 2D 凸包 + 旋转卡壳最小面积矩形（OBB 足迹）-> 报告/JSON/SVG

用法：
  python validate_extraction.py <tileset_dir> [--tiles c_12_19,... | --all]
         [--out out_dir] [--no-split] [--split-area 30000] [--split-depth 2]
"""
import json
import math
import os
import struct
import sys

WGS84_R = 6378137.0


# ---------------- b3dm / glb 解析 ----------------

def parse_b3dm(path):
    data = open(path, 'rb').read()
    magic, version, byte_len, ft_json_len, ft_bin_len, bt_json_len, bt_bin_len = \
        struct.unpack_from('<7I', data, 0)
    if magic != 0x6D643362:  # 'b3dm'
        raise ValueError('not a b3dm: ' + path)
    off = 28
    ft_json = json.loads(data[off:off + ft_json_len] or b'{}')
    rtc = ft_json.get('RTC_CENTER', [0.0, 0.0, 0.0])
    off += ft_json_len + ft_bin_len + bt_json_len + bt_bin_len

    gmagic, gver, glen = struct.unpack_from('<3I', data, off)
    if gmagic != 0x46546C67:  # 'glTF'
        raise ValueError('no glb chunk in ' + path)
    off += 12
    chunk_len, chunk_type = struct.unpack_from('<2I', data, off)
    off += 8
    gltf = json.loads(data[off:off + chunk_len])
    off += chunk_len
    bin_chunk = b''
    if off + 8 <= len(data):
        blen, btype = struct.unpack_from('<2I', data, off)
        off += 8
        bin_chunk = data[off:off + blen]

    def read_accessor(idx):
        acc = gltf['accessors'][idx]
        bv = gltf['bufferViews'][acc['bufferView']]
        start = bv.get('byteOffset', 0) + acc.get('byteOffset', 0)
        count = acc['count']
        ncomp = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[acc['type']]
        fmt = {5120: 'b', 5121: 'B', 5122: 'h', 5123: 'H', 5125: 'I', 5126: 'f'}[acc['componentType']]
        size = struct.calcsize(fmt)
        stride = bv.get('byteStride') or ncomp * size
        out = []
        for i in range(count):
            o = start + i * stride
            vals = struct.unpack_from('<' + fmt * ncomp, bin_chunk, o)
            out.append(vals if ncomp > 1 else vals[0])
        return out

    verts = []
    tris = []
    for mesh in gltf.get('meshes', []):
        for prim in mesh.get('primitives', []):
            pos = read_accessor(prim['attributes']['POSITION'])
            base = len(verts)
            verts.extend(pos)
            if 'indices' in prim:
                idx = read_accessor(prim['indices'])
                tris.extend([(idx[i] + base, idx[i + 1] + base, idx[i + 2] + base)
                             for i in range(0, len(idx), 3)])
            else:
                tris.extend([(i + base, i + 1 + base, i + 2 + base)
                             for i in range(0, len(pos), 3)])
    return verts, tris, rtc


# ---------------- 坐标系：ECEF -> ENU ----------------

def enu_basis(lon_rad, lat_rad):
    sl, cl = math.sin(lon_rad), math.cos(lon_rad)
    sp, cp = math.sin(lat_rad), math.cos(lat_rad)
    e = (-sl, cl, 0.0)
    n = (-sp * cl, -sp * sl, cp)
    u = (cp * cl, cp * sl, sp)
    return e, n, u


def ecef_of(lon_rad, lat_rad, h):
    # WGS84 大地坐标（经/纬度为大地纬度）-> ECEF，避免球近似带来的 ~20km 偏差
    sl, cl = math.sin(lon_rad), math.cos(lon_rad)
    sp, cp = math.sin(lat_rad), math.cos(lat_rad)
    a = WGS84_R
    e2 = 0.00669437999014
    n = a / math.sqrt(1.0 - e2 * sp * sp)
    return ((n + h) * cp * cl, (n + h) * cp * sl, (n * (1.0 - e2) + h) * sp)


def to_enu(verts, rtc, lon_rad, lat_rad):
    """verts: b3dm 局部坐标；返回 ENU 局部坐标列表（米）。"""
    e, n, u = enu_basis(lon_rad, lat_rad)
    ref = ecef_of(lon_rad, lat_rad, 0.0)
    out = []
    for v in verts:
        w = (v[0] + rtc[0] - ref[0], v[1] + rtc[1] - ref[1], v[2] + rtc[2] - ref[2])
        out.append((w[0] * e[0] + w[1] * e[1] + w[2] * e[2],
                    w[0] * n[0] + w[1] * n[1] + w[2] * n[2],
                    w[0] * u[0] + w[1] * u[1] + w[2] * u[2]))
    return out


# ---------------- 连通域聚类 ----------------

def cluster(verts, tris, eps=0.01):
    """按量化顶点共享做 union-find。返回簇列表，每簇为顶点索引列表。"""
    inv = 1.0 / eps
    canon = {}
    vid = []
    rep = {}  # canon id -> vert index
    for i, v in enumerate(verts):
        key = (round(v[0] * inv), round(v[1] * inv), round(v[2] * inv))
        k = canon.get(key)
        if k is None:
            k = len(canon)
            canon[key] = k
            rep[k] = i
        vid.append(k)

    parent = list(range(len(canon)))

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    def union(a, b):
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[ra] = rb

    for a, b, c in tris:
        union(vid[a], vid[b])
        union(vid[b], vid[c])

    groups = {}
    for k in range(len(canon)):
        groups.setdefault(find(k), []).append(rep[k])
    return list(groups.values())


# ---------------- 大簇二次分割：2D 足迹栅格化 + DBSCAN ----------------
#
# 实测背景（hefei_tiles/c_12_19，5865 簇中有 9 个 >3 万 m²）：
#   这些大簇是「带窄颈的不规则连体屋顶 / 简化三角网片」——2D 投影三角形
#   边长可达 240m，顶面三角形横跨整片，没有闭合的逐栋矩形轮廓，并非
#   「多栋楼贴邻过合并」。直接对稀疏顶点做 DBSCAN 会退化成「每 2 点一簇」；
#   对三角形足迹栅格化后做 DBSCAN 又只会得到 1 个整片连通簇。
# 因此采用「密度感知 DBSCAN」：先按局部密度腐蚀掉窄颈格（等价于把窄颈
# 当作噪声），DBSCAN 在剩余 core 格上得到多个 seed 簇，再按 seed 质心做
# Voronoi 分配把全部原始格切给最近子簇。每个子块回收原始顶点重算 OBB 与高度。

LARGE_CLUSTER_AREA = 30000.0   # m²，超过该面积的簇尝试二次分割
SPLIT_GRID_STEP = 2.0          # m，三角形足迹栅格步长
SPLIT_DBSCAN_EPS = 3.0         # m，密度邻域半径（1.5*step ≈ 8 邻域）
SPLIT_MIN_SAMPLES = 2          # core 点的最小邻居数（含自身）
SPLIT_MIN_PART_AREA = 200.0    # m²，小于此面积的子块视为碎片丢弃
SPLIT_MIN_PART_VERTS = 6       # 子块最少原始顶点数
SPLIT_MAX_ERODE = 8            # 形态学腐蚀最大层数（格）
SPLIT_MAX_PARTS = 10           # 单个大簇最多拆成几块
SPLIT_MIN_SEED_CELLS = 20      # seed 簇至少包含的 core 格数（更小的视为噪声）


def _erode_cells(cell_keys, k):
    """8 邻域形态学腐蚀 k 层，返回仍为 core 的格集合。"""
    cur = set(cell_keys)
    for _ in range(k):
        nxt = set()
        for (i, j) in cur:
            if all((i + di, j + dj) in cur
                   for di in (-1, 0, 1) for dj in (-1, 0, 1)):
                nxt.add((i, j))
        cur = nxt
        if not cur:
            break
    return cur


def split_large_cluster(verts, vert_idx, tri_list,
                        step=SPLIT_GRID_STEP, eps=SPLIT_DBSCAN_EPS,
                        min_samples=SPLIT_MIN_SAMPLES,
                        min_area=SPLIT_MIN_PART_AREA,
                        min_verts=SPLIT_MIN_PART_VERTS,
                        max_erode=SPLIT_MAX_ERODE,
                        max_parts=SPLIT_MAX_PARTS):
    """对一个大簇做「2D DBSCAN 二次分割」。

    实测：这片白膜的 >3 万 m² 大簇是带窄颈的不规则连体屋顶（三角网片），
    直接 DBSCAN 会得到 1 个簇（整片连通）。因此先按局部密度腐蚀掉窄颈格，
    再对剩余 core 格做 DBSCAN 得到若干 seed 簇，最后按 seed 质心做 Voronoi
    分配把全部原始格切给最近子簇 —— 相当于把「窄颈」当作 DBSCAN 的噪声处理。

    vert_idx : 该簇的原始顶点索引（全局）
    tri_list : 该簇的三角形，元素为 (ia, ib, ic) 全局顶点索引
    返回 (parts, meta)：parts 为 [{'verts', 'rect', 'z0', 'z1', 'tris'}, ...]
    """
    from collections import defaultdict, Counter
    cells = rasterize_footprint(verts, tri_list, step)
    if not cells:
        return [], {'cells': 0, 'erode_k': 0, 'dbscan_clusters': 0}

    keys0 = set(cells)
    # 1) 自适应腐蚀：找第一个能分出 2..max_parts 个足够大 seed 簇的层数
    seeds = None
    chosen_k = 0
    seed_count = 0
    for k in range(0, max_erode + 1):
        core = _erode_cells(keys0, k)
        if len(core) < SPLIT_MIN_SEED_CELLS:
            break
        core_list = sorted(core)
        pts = [(cells[c][0], cells[c][1]) for c in core_list]
        labels, nc = dbscan_2d(pts, eps, min_samples)
        sizes = Counter(l for l in labels if l >= 0)
        # 小簇按 DBSCAN 语义视为噪声丢弃，只保留足够大的 seed 簇
        keep = {l for l, s in sizes.items() if s >= SPLIT_MIN_SEED_CELLS}
        if 2 <= len(keep) <= max_parts:
            remap = {l: i for i, l in enumerate(sorted(keep))}
            seeds = [(c, remap[l]) for c, l in zip(core_list, labels) if l in keep]
            chosen_k, seed_count = k, len(keep)
            break
    meta = {'cells': len(cells), 'erode_k': chosen_k,
            'dbscan_clusters': seed_count, 'seed_cells': len(seeds or [])}
    if not seeds:
        return [], meta

    # 2) 以各 seed 簇质心做 Voronoi 分配，把全部原始格切给最近的子簇。
    #    实测：测地膨胀会被最大的 seed 吞掉整片（#1128 主块仍 7.8 万 m²），
    #    Voronoi 按空间位置切分更均衡，主块降到 3.9 万 m²。
    acc = defaultdict(lambda: [0.0, 0.0, 0])
    for c, l in seeds:
        acc[l][0] += cells[c][0]
        acc[l][1] += cells[c][1]
        acc[l][2] += 1
    centers = {l: (a[0] / a[2], a[1] / a[2]) for l, a in acc.items()}
    owner = {}
    for c in keys0:
        x, y = cells[c][0], cells[c][1]
        owner[c] = min(centers,
                       key=lambda l: (x - centers[l][0]) ** 2 +
                                     (y - centers[l][1]) ** 2)

    # 3) 格 -> 三角形 -> 子簇投票（跨子簇的三角形归多数票）
    tri_votes = defaultdict(Counter)
    for k, lab in owner.items():
        tri_votes[cells[k][2]][lab] += 1
    tri_part = {ti: c.most_common(1)[0][0] for ti, c in tri_votes.items()}

    # 4) 兜底：没被任何格命中的三角形，按重心最近的已分配格归簇
    for ti, (ia, ib, ic) in enumerate(tri_list):
        if ti in tri_part:
            continue
        cx = (verts[ia][0] + verts[ib][0] + verts[ic][0]) / 3.0
        cy = (verts[ia][1] + verts[ib][1] + verts[ic][1]) / 3.0
        ki, kj = int(math.floor(cx / step)), int(math.floor(cy / step))
        best_lab, best_d = None, None
        for di in (-3, -2, -1, 0, 1, 2, 3):
            for dj in (-3, -2, -1, 0, 1, 2, 3):
                k = (ki + di, kj + dj)
                if k not in owner:
                    continue
                d = (cells[k][0] - cx) ** 2 + (cells[k][1] - cy) ** 2
                if best_d is None or d < best_d:
                    best_d, best_lab = d, owner[k]
        if best_lab is not None:
            tri_part[ti] = best_lab

    part_tris = defaultdict(list)
    for ti, lab in tri_part.items():
        part_tris[lab].append(tri_list[ti])

    # 5) 每个子簇回收原始顶点，重算 OBB 与高度
    parts = []
    for lab, ts in part_tris.items():
        vs = sorted(set(i for t in ts for i in t))
        if len(vs) < min_verts:
            continue
        rect = min_area_rect([(verts[i][0], verts[i][1]) for i in vs])
        if rect is None or rect['area'] < min_area:
            continue
        zs = [verts[i][2] for i in vs]
        parts.append({
            'verts': vs, 'rect': rect,
            'z0': min(zs), 'z1': max(zs),
            'tris': len(ts), 'tris_idx': ts,
        })
    parts.sort(key=lambda p: -p['rect']['area'])
    meta.update({'parts_raw': len(part_tris), 'parts_valid': len(parts)})
    return parts, meta


def cluster_detailed(verts, tris, eps=0.01):
    """与 cluster() 相同的量化共享顶点 union-find，但同时返回每簇的三角形索引。
    返回 [(vert_indices, tri_indices), ...]"""
    inv = 1.0 / eps
    canon = {}
    vid = []
    rep = {}
    for i, v in enumerate(verts):
        key = (round(v[0] * inv), round(v[1] * inv), round(v[2] * inv))
        k = canon.get(key)
        if k is None:
            k = len(canon)
            canon[key] = k
            rep[k] = i
        vid.append(k)

    parent = list(range(len(canon)))

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    def union(a, b):
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[ra] = rb

    for a, b, c in tris:
        union(vid[a], vid[b])
        union(vid[b], vid[c])

    gv, gt = {}, {}
    for k in range(len(canon)):
        gv.setdefault(find(k), []).append(rep[k])
    for ti, (a, b, c) in enumerate(tris):
        gt.setdefault(find(vid[a]), []).append(ti)
    return [(gv[r], gt.get(r, [])) for r in gv]


def _point_in_tri(px, py, p):
    (x1, y1), (x2, y2), (x3, y3) = p
    d1 = (x2 - x1) * (py - y1) - (y2 - y1) * (px - x1)
    d2 = (x3 - x2) * (py - y2) - (y3 - y2) * (px - x2)
    d3 = (x1 - x3) * (py - y3) - (y1 - y3) * (px - x3)
    return (d1 >= 0 and d2 >= 0 and d3 >= 0) or (d1 <= 0 and d2 <= 0 and d3 <= 0)


def rasterize_footprint(verts, tri_list, step):
    """把大簇三角形的 2D 投影栅格化为占据格。

    返回 {(i, j): (cx, cy, tri_local_idx)}；每个格记录首个覆盖它的三角形。
    除格心采样外，还沿三角形三条边按 step/2 补点，避免细长墙面三角形
    （最长边可达 180m）一个格心都没命中而整段丢失。
    """
    cells = {}

    def put(x, y, ti):
        k = (int(math.floor(x / step)), int(math.floor(y / step)))
        if k not in cells:
            cells[k] = ((k[0] + 0.5) * step, (k[1] + 0.5) * step, ti)

    for ti, (ia, ib, ic) in enumerate(tri_list):
        p = [(verts[ia][0], verts[ia][1]),
             (verts[ib][0], verts[ib][1]),
             (verts[ic][0], verts[ic][1])]
        xs = [q[0] for q in p]
        ys = [q[1] for q in p]
        i0, i1 = int(math.floor(min(xs) / step)), int(math.floor(max(xs) / step))
        j0, j1 = int(math.floor(min(ys) / step)), int(math.floor(max(ys) / step))
        # 保护：单个三角形跨格过多时只走边采样
        if (i1 - i0 + 1) * (j1 - j0 + 1) <= 40000:
            for i in range(i0, i1 + 1):
                for j in range(j0, j1 + 1):
                    x, y = (i + 0.5) * step, (j + 0.5) * step
                    if _point_in_tri(x, y, p):
                        put(x, y, ti)
        for q0, q1 in ((p[0], p[1]), (p[1], p[2]), (p[2], p[0])):
            length = math.hypot(q1[0] - q0[0], q1[1] - q0[1])
            n = max(1, int(length / (step * 0.5)))
            for s in range(n + 1):
                t = s / float(n)
                put(q0[0] + (q1[0] - q0[0]) * t,
                    q0[1] + (q1[1] - q0[1]) * t, ti)
    return cells


def dbscan_2d(points, eps, min_samples):
    """标准 DBSCAN（栅格加速邻域查询）。返回 (labels, cluster_count)。
    labels: >=0 为簇号，-1 为噪声。"""
    from collections import defaultdict, deque
    grid = defaultdict(list)
    for i, (x, y) in enumerate(points):
        grid[(int(math.floor(x / eps)), int(math.floor(y / eps)))].append(i)
    eps2 = eps * eps

    def neighbors(i):
        x, y = points[i]
        gx, gy = int(math.floor(x / eps)), int(math.floor(y / eps))
        out = []
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for j in grid.get((gx + dx, gy + dy), ()):
                    if (points[j][0] - x) ** 2 + (points[j][1] - y) ** 2 <= eps2:
                        out.append(j)
        return out

    labels = [-2] * len(points)   # -2 未访问
    cid = 0
    for i in range(len(points)):
        if labels[i] != -2:
            continue
        nb = neighbors(i)
        if len(nb) < min_samples:
            labels[i] = -1
            continue
        labels[i] = cid
        q = deque(nb)
        while q:
            j = q.popleft()
            if labels[j] == -1:          # 边界点归入当前簇
                labels[j] = cid
            if labels[j] != -2:
                continue
            labels[j] = cid
            nb2 = neighbors(j)
            if len(nb2) >= min_samples:
                q.extend(nb2)
        cid += 1
    return labels, cid


# ---------------- OBB（旋转卡壳最小面积矩形） ----------------

def convex_hull(pts):
    pts = sorted(set(pts))
    if len(pts) <= 1:
        return pts

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    lower = []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    upper = []
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]


def min_area_rect(pts):
    """pts: [(x,y),...] -> dict(w, d, yaw_deg, cx, cy, area)"""
    hull = convex_hull(pts)
    if len(hull) == 0:
        return None
    if len(hull) < 3:
        xs = [p[0] for p in hull] or [0.0]
        ys = [p[1] for p in hull] or [0.0]
        return {'w': max(xs) - min(xs), 'd': max(ys) - min(ys), 'yaw_deg': 0.0,
                'cx': sum(xs) / len(xs), 'cy': sum(ys) / len(ys),
                'area': (max(xs) - min(xs)) * (max(ys) - min(ys))}
    best = None
    n = len(hull)
    for i in range(n):
        ax, ay = hull[i]
        bx, by = hull[(i + 1) % n]
        ang = math.atan2(by - ay, bx - ax)
        ca, sa = math.cos(-ang), math.sin(-ang)
        rot = [(x * ca - y * sa, x * sa + y * ca) for x, y in hull]
        xs = [p[0] for p in rot]
        ys = [p[1] for p in rot]
        w = max(xs) - min(xs)
        d = max(ys) - min(ys)
        area = w * d
        if best is None or area < best['area']:
            cx = (max(xs) + min(xs)) / 2.0
            cy = (max(ys) + min(ys)) / 2.0
            ca2, sa2 = math.cos(ang), math.sin(ang)
            best = {'w': w, 'd': d, 'yaw_deg': math.degrees(ang),
                    'cx': cx * ca2 - cy * sa2, 'cy': cx * sa2 + cy * ca2,
                    'area': area}
    return best


# ---------------- tileset.json ----------------

def load_tiles(tileset_dir):
    ts = json.load(open(os.path.join(tileset_dir, 'tileset.json'), 'r', encoding='utf-8'))
    tiles = []

    def walk(node):
        content = node.get('content')
        bv = node.get('boundingVolume', {})
        if content and 'uri' in content:
            tiles.append({'uri': content['uri'], 'region': bv.get('region')})
        for c in node.get('children', []):
            walk(c)

    walk(ts['root'])
    return tiles


def region_size_m(region):
    lon0, lat0, lon1, lat1 = region[0], region[1], region[2], region[3]
    mid_lat = (lat0 + lat1) / 2.0
    dx = (lon1 - lon0) * math.cos(mid_lat) * WGS84_R
    dy = (lat1 - lat0) * WGS84_R
    return dx, dy, region[4], region[5]


# ---------------- SVG 足迹可视化 ----------------

def render_tile_svg(result, out_path):
    """把一 Tile 的建筑 OBB 足迹画成 SVG，颜色按高度分档。"""
    dx, dy = result['tile_size_m']
    scale = min(900.0 / max(dx, 1), 900.0 / max(dy, 1))
    wpx, hpx = dx * scale + 40, dy * scale + 60

    def color(h):
        if h < 10:
            return '#8bc34a'   # 低层 绿
        if h < 30:
            return '#ffb300'   # 多层 橙
        return '#e53935'       # 高层 红

    parts = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" '
        'viewBox="0 0 %d %d">' % (wpx, hpx, wpx, hpx),
        '<rect width="100%" height="100%" fill="#101418"/>',
        '<text x="20" y="24" fill="#e8eaed" font-size="14">%s  %.0fx%.0fm  buildings=%d  split=%d/%d</text>'
        % (result['tile'], dx, dy, len(result['buildings']),
           result.get('split', {}).get('split_ok', 0),
           result.get('split', {}).get('large_clusters', 0)),
        '<g transform="translate(20,40)">',
    ]
    for b in result['buildings']:
        x = (b['cx'] + dx / 2.0) * scale
        y = (dy / 2.0 - b['cy']) * scale
        w = b['w'] * scale
        d = b['d'] * scale
        is_split = b.get('part') is not None
        stroke = '#00e5ff' if is_split else '#000000'
        sw = 0.9 if is_split else 0.3
        parts.append(
            '<g transform="translate(%.1f,%.1f) rotate(%.1f)">'
            '<rect x="%.1f" y="%.1f" width="%.1f" height="%.1f" fill="%s" fill-opacity="0.75" stroke="%s" stroke-width="%.1f"/></g>'
            % (x, y, -b['yaw_deg'], -w / 2, -d / 2, w, d, color(b['height']), stroke, sw))
    parts.append('</g><text x="20" y="%d" fill="#9aa0a6" font-size="11">'
                 '绿 &lt;10m / 橙 10-30m / 红 &gt;30m  ·  青色描边 = DBSCAN 二次分割子块</text>' % (hpx - 12))
    parts.append('</svg>')
    open(out_path, 'w', encoding='utf-8').write(''.join(parts))


# ---------------- 主流程 ----------------

def analyze_tile(tileset_dir, tile, min_cluster_verts=6,
                 do_split=True, split_depth=2):
    path = os.path.join(tileset_dir, tile['uri'])
    verts_local, tris, rtc = parse_b3dm(path)
    region = tile['region']
    lon_c = (region[0] + region[2]) / 2.0
    lat_c = (region[1] + region[3]) / 2.0
    enu = to_enu(verts_local, rtc, lon_c, lat_c)

    # 与 cluster() 相同的分组顺序，但同时拿到每簇的三角形
    groups = cluster_detailed(enu, tris, eps=0.01)
    groups = [(v, [tris[k] for k in ts])
              for v, ts in groups if len(v) >= min_cluster_verts]

    dx, dy, hmin, hmax = region_size_m(region)
    half_x, half_y = dx / 2.0, dy / 2.0
    # ENU -> 大地坐标的局部线性化系数（5km 范围误差 < 0.1m）
    sp = math.sin(lat_c)
    e2 = 0.00669437999014
    n_r = WGS84_R / math.sqrt(1.0 - e2 * sp * sp)
    m_r = WGS84_R * (1.0 - e2) / (1.0 - e2 * sp * sp) ** 1.5

    def make_building(vert_idx, rect, uid, ci, part=None,
                      parent_area=None, split_depth=0):
        pts = [(enu[i][0], enu[i][1]) for i in vert_idx]
        zs = [enu[i][2] for i in vert_idx]
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        z0, z1 = min(zs), max(zs)
        margin = 0.5
        touches = (min(xs) < -half_x + margin or max(xs) > half_x - margin or
                   min(ys) < -half_y + margin or max(ys) > half_y - margin)
        h = z1 - z0
        b = {
            'cluster': ci, 'part': part, 'uid': uid, 'verts': len(vert_idx),
            'w': round(rect['w'], 2), 'd': round(rect['d'], 2),
            'yaw_deg': round(rect['yaw_deg'], 1),
            'cx': round(rect['cx'], 2), 'cy': round(rect['cy'], 2),
            'z_min': round(z0, 2), 'z_max': round(z1, 2),
            'height': round(h, 2), 'floors_est': max(1, round(h / 3.3)),
            'area': round(rect['area'], 1),
            'touches_tile_border': touches,
            'lon': round(math.degrees(lon_c + rect['cx'] / (n_r * math.cos(lat_c))), 8),
            'lat': round(math.degrees(lat_c + rect['cy'] / m_r), 8),
            'alt': round(z0, 2),
        }
        if parent_area is not None:
            b['split_from_area'] = round(parent_area, 1)
            b['split_depth'] = split_depth
        return b

    def expand_parts(vert_idx, tri_list, depth_left):
        """递归二次分割：对仍然超标（>LARGE_CLUSTER_AREA）的子块再切一层。"""
        parts, _ = split_large_cluster(enu, vert_idx, tri_list)
        out = []
        for p in parts:
            p['split_depth'] = 1
            if (depth_left > 1 and p['rect']['area'] > LARGE_CLUSTER_AREA
                    and len(p['tris_idx']) >= 8):
                sub = expand_parts(p['verts'], p['tris_idx'], depth_left - 1)
                if len(sub) >= 2:
                    for q in sub:
                        q['split_depth'] += 1
                    out.extend(sub)
                    continue
            out.append(p)
        return out

    buildings = []
    split_stats = {'large_clusters': 0, 'split_ok': 0,
                   'split_failed': 0, 'parts': 0, 'details': []}
    for ci, (cl, ctris) in enumerate(groups):
        pts = [(enu[i][0], enu[i][1]) for i in cl]
        rect = min_area_rect(pts)
        if rect is None:
            continue
        is_large = do_split and rect['area'] > LARGE_CLUSTER_AREA
        if is_large:
            split_stats['large_clusters'] += 1
            parts = expand_parts(cl, ctris, split_depth)
            if len(parts) >= 2:
                split_stats['split_ok'] += 1
                split_stats['parts'] += len(parts)
                split_stats['details'].append({
                    'cluster': ci, 'parent_area': round(rect['area'], 1),
                    'parts': [round(p['rect']['area'], 1) for p in parts],
                    'max_depth': max(p['split_depth'] for p in parts),
                })
                for pi, p in enumerate(parts):
                    buildings.append(make_building(
                        p['verts'], p['rect'], '%d_%d' % (ci, pi),
                        ci, pi, rect['area'], p['split_depth']))
                continue
            split_stats['split_failed'] += 1
        b = make_building(cl, rect, str(ci), ci)
        if is_large:
            b['split_failed'] = True
        buildings.append(b)
    buildings.sort(key=lambda b: -b['area'])
    return {
        'tile': tile['uri'],
        'tile_size_m': [round(dx, 1), round(dy, 1)],
        'raw_clusters': len(groups),
        'split': split_stats,
        'buildings': buildings,
    }


def main():
    args = sys.argv[1:]
    if not args:
        print(__doc__)
        return
    tileset_dir = args[0]
    tile_sel = None
    do_all = '--all' in args
    do_split = '--no-split' not in args
    split_area = None
    split_depth = 2
    out_dir = os.path.join(tileset_dir, '..', 'cbg_extraction_out')
    for i, a in enumerate(args):
        if a == '--tiles' and i + 1 < len(args):
            tile_sel = args[i + 1].split(',')
        if a == '--out' and i + 1 < len(args):
            out_dir = args[i + 1]
        if a == '--split-area' and i + 1 < len(args):
            split_area = float(args[i + 1])
        if a == '--split-depth' and i + 1 < len(args):
            split_depth = int(args[i + 1])
    if split_area is not None:
        globals()['LARGE_CLUSTER_AREA'] = split_area
    os.makedirs(out_dir, exist_ok=True)

    tiles = load_tiles(tileset_dir)
    print('tiles in tileset.json:', len(tiles))

    if do_all:
        sel = tiles
    elif tile_sel is not None:
        sel = [t for t in tiles
               if t['uri'].replace('.b3dm', '') in tile_sel]
    else:
        sel = tiles[:10]

    results = []
    total_b = 0
    border_hits = 0
    split_sum = {'large_clusters': 0, 'split_ok': 0,
                 'split_failed': 0, 'parts': 0}
    for t in sel:
        try:
            r = analyze_tile(tileset_dir, t, do_split=do_split,
                             split_depth=split_depth)
        except Exception as ex:
            print('FAIL', t['uri'], ex)
            continue
        results.append(r)
        render_tile_svg(r, os.path.join(out_dir, r['tile'].replace('.b3dm', '.svg')))
        nb = len(r['buildings'])
        total_b += nb
        nb_border = sum(1 for b in r['buildings'] if b['touches_tile_border'])
        border_hits += nb_border
        s = r['split']
        for k in split_sum:
            split_sum[k] += s[k]
        print('%s  size=%.0fx%.0fm  clusters=%d  buildings=%d (border=%d)  split=%d/%d parts=%d' % (
            r['tile'], r['tile_size_m'][0], r['tile_size_m'][1],
            r['raw_clusters'], nb, nb_border,
            s['split_ok'], s['large_clusters'], s['parts']))
        for b in r['buildings'][:6]:
            tag = 'SPLIT' if b.get('part') is not None else (
                'SPLIT-FAIL' if b.get('split_failed') else '')
            print('    #%-8s v=%5d  %.1fx%.1fm yaw=%5.1f  h=%5.1fm ~%2dF  area=%7.1f %s' % (
                b['uid'], b['verts'], b['w'], b['d'], b['yaw_deg'],
                b['height'], b['floors_est'], b['area'], tag))

    summary = {
        'tiles_analyzed': len(results),
        'buildings_total': total_b,
        'border_touching': border_hits,
        'split_enabled': do_split,
        'large_cluster_area_threshold': LARGE_CLUSTER_AREA,
        'split_max_depth': split_depth,
        'split_summary': split_sum,
        'results': results,
    }
    out_json = os.path.join(out_dir, 'extraction_report.json')
    json.dump(summary, open(out_json, 'w', encoding='utf-8'),
              ensure_ascii=False, indent=1)

    # 供 UE 场景验证使用的扁平清单（CesiumGeoreference 可直接消费）
    flat = []
    for r in results:
        for b in r['buildings']:
            flat.append({
                'id': '%s#%s' % (r['tile'].replace('.b3dm', ''), b['uid']),
                'lon': b['lon'], 'lat': b['lat'], 'alt': b['alt'],
                'w': b['w'], 'd': b['d'], 'h': b['height'],
                'yaw_deg': b['yaw_deg'], 'ue_yaw_deg': -b['yaw_deg'],
                'verts': b['verts'],
            })
    cesium_json = os.path.join(out_dir, 'cesium_buildings.json')
    json.dump({'count': len(flat), 'buildings': flat},
              open(cesium_json, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
    print('wrote', cesium_json)
    print('\nwrote', out_json)
    print('buildings=%d, border-touching=%d (%.0f%%)' % (
        total_b, border_hits, 100.0 * border_hits / max(1, total_b)))
    if do_split:
        print('large clusters=%d (>%.0f m2): split_ok=%d  split_failed=%d  parts=%d' % (
            split_sum['large_clusters'], LARGE_CLUSTER_AREA,
            split_sum['split_ok'], split_sum['split_failed'], split_sum['parts']))


if __name__ == '__main__':
    main()
