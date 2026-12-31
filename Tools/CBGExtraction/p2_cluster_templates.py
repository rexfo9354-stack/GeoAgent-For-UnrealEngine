# -*- coding: utf-8 -*-
"""
P2 — Cluster geometric (+ weak roof) features into template prototypes.

Reads P1 CSV, runs weighted standardized K-Means (pure NumPy; no sklearn),
writes:
  - templates.json              prototype parameters per TemplateId
  - buildings_with_template.csv every building + TemplateId + distance
  - cluster_report.json         K search, sizes, suggested K
  - cluster_overview.svg        simple 2D PCA-ish scatter (first 2 feature PCs)

Goal: answer how many *effective* geometric templates the TIF-region set supports.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
import os
import sys
from collections import Counter, defaultdict
from typing import Dict, List, Optional, Tuple

import numpy as np

from cbg_geo import CLUSTER_FEATURE_COLS, CLUSTER_FEATURE_WEIGHTS


def load_features(csv_path: str) -> List[Dict]:
    with open(csv_path, "r", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def to_matrix(rows: List[Dict], cols: List[str]) -> np.ndarray:
    mat = np.zeros((len(rows), len(cols)), dtype=np.float64)
    for i, row in enumerate(rows):
        for j, c in enumerate(cols):
            try:
                mat[i, j] = float(row.get(c, 0.0) or 0.0)
            except (TypeError, ValueError):
                mat[i, j] = 0.0
    return mat


def standardize(mat: np.ndarray) -> Tuple[np.ndarray, np.ndarray, np.ndarray]:
    mean = mat.mean(axis=0)
    std = mat.std(axis=0)
    std[std < 1e-8] = 1.0
    return (mat - mean) / std, mean, std


def apply_weights(z: np.ndarray, cols: List[str], weights: Dict[str, float]) -> np.ndarray:
    w = np.array([weights.get(c, 1.0) for c in cols], dtype=np.float64)
    return z * w


def kmeans(
    x: np.ndarray,
    k: int,
    seed: int = 20261203,
    max_iter: int = 80,
    n_init: int = 8,
) -> Tuple[np.ndarray, np.ndarray, float]:
    """Return (labels, centers, inertia). Pure NumPy."""
    rng = np.random.default_rng(seed)
    n = x.shape[0]
    k = max(1, min(k, n))
    best_labels = None
    best_centers = None
    best_inertia = float("inf")

    for init in range(n_init):
        # kmeans++ style seeding
        centers = np.empty((k, x.shape[1]), dtype=np.float64)
        first = int(rng.integers(0, n))
        centers[0] = x[first]
        closest = np.full(n, np.inf)
        for ci in range(1, k):
            d2 = ((x - centers[ci - 1]) ** 2).sum(axis=1)
            closest = np.minimum(closest, d2)
            total = float(closest.sum())
            if total <= 1e-12:
                centers[ci] = x[int(rng.integers(0, n))]
            else:
                probs = closest / total
                centers[ci] = x[int(rng.choice(n, p=probs))]

        labels = np.zeros(n, dtype=np.int32)
        for _ in range(max_iter):
            # assign
            d2 = ((x[:, None, :] - centers[None, :, :]) ** 2).sum(axis=2)
            new_labels = d2.argmin(axis=1).astype(np.int32)
            if np.array_equal(new_labels, labels):
                labels = new_labels
                break
            labels = new_labels
            # update
            for ci in range(k):
                mask = labels == ci
                if not np.any(mask):
                    centers[ci] = x[int(rng.integers(0, n))]
                else:
                    centers[ci] = x[mask].mean(axis=0)

        d2 = ((x - centers[labels]) ** 2).sum(axis=1)
        inertia = float(d2.sum())
        if inertia < best_inertia:
            best_inertia = inertia
            best_labels = labels.copy()
            best_centers = centers.copy()

    assert best_labels is not None and best_centers is not None
    return best_labels, best_centers, best_inertia


def silhouette_approx(x: np.ndarray, labels: np.ndarray, sample_cap: int = 400) -> float:
    """Mean silhouette on a subsample (O(n^2) avoided for large n)."""
    n = x.shape[0]
    if n < 3:
        return 0.0
    rng = np.random.default_rng(7)
    idx = np.arange(n) if n <= sample_cap else rng.choice(n, size=sample_cap, replace=False)
    xs = x[idx]
    ls = labels[idx]
    uniq = np.unique(ls)
    if len(uniq) < 2:
        return 0.0
    scores = []
    for i in range(len(idx)):
        same = xs[ls == ls[i]]
        if len(same) < 2:
            continue
        a = np.linalg.norm(same - xs[i], axis=1).sum() / (len(same) - 1)
        b = float("inf")
        for c in uniq:
            if c == ls[i]:
                continue
            other = xs[ls == c]
            if len(other) == 0:
                continue
            b = min(b, float(np.linalg.norm(other - xs[i], axis=1).mean()))
        if not math.isfinite(b):
            continue
        scores.append((b - a) / max(a, b, 1e-9))
    return float(np.mean(scores)) if scores else 0.0


def pca2(x: np.ndarray) -> np.ndarray:
    """Project to 2D via top-2 eigenvectors of covariance (for SVG only)."""
    xc = x - x.mean(axis=0)
    # economy SVD
    _, _, vt = np.linalg.svd(xc, full_matrices=False)
    return xc @ vt[:2].T


def build_templates(rows: List[Dict], labels: np.ndarray) -> List[Dict]:
    templates = []
    by = defaultdict(list)
    for row, lab in zip(rows, labels):
        by[int(lab)].append(row)

    for tid in sorted(by.keys()):
        group = by[tid]
        def med(key, cast=float):
            vals = sorted(cast(r[key]) for r in group)
            return vals[len(vals) // 2]

        roof_hist = Counter(r["roof_color"] for r in group)
        dominant_roof = roof_hist.most_common(1)[0][0]
        templates.append(
            {
                "template_id": "T%02d" % tid,
                "cluster_index": tid,
                "count": len(group),
                "prototype": {
                    "w_m": round(med("w_m"), 2),
                    "d_m": round(med("d_m"), 2),
                    "h_m": round(med("h_m"), 2),
                    "area_m2": round(med("area_m2"), 2),
                    "aspect_ratio": round(med("aspect_ratio"), 3),
                    "rectangularity": round(med("rectangularity"), 3),
                    "compactness": round(med("compactness"), 3),
                    "floors_est": int(med("floors_est", int)),
                    "ring_pts": int(med("ring_pts", int)),
                    "yaw_deg_ref": 0.0,
                },
                "roof_color_mode": dominant_roof,
                "roof_color_hist": dict(roof_hist),
                "example_objectids": [int(r["objectid"]) for r in group[:8]],
            }
        )
    return templates


def svg_scatter(path: str, xy: np.ndarray, labels: np.ndarray, title: str):
    w, h = 900, 700
    pad = 40
    xs, ys = xy[:, 0], xy[:, 1]
    xmin, xmax = float(xs.min()), float(xs.max())
    ymin, ymax = float(ys.min()), float(ys.max())
    dx = max(xmax - xmin, 1e-6)
    dy = max(ymax - ymin, 1e-6)

    def sx(v):
        return pad + (v - xmin) / dx * (w - 2 * pad)

    def sy(v):
        return h - pad - (v - ymin) / dy * (h - 2 * pad)

    palette = [
        "#ff8a3c", "#42d1a6", "#58a6ff", "#a78bfa", "#ff5a6e",
        "#e0b06f", "#6fb3e0", "#c8bfae", "#9b6a58", "#7f8b98",
        "#d4cec2", "#93a0ab", "#b9af9f", "#d7d8d5", "#6c8195",
        "#a89a88", "#63dcb4", "#ffb27a", "#8d9aa5", "#5ae0b6",
    ]
    lines = [
        '<?xml version="1.0" encoding="UTF-8"?>',
        '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d">' % (w, h),
        '<rect width="100%%" height="100%%" fill="#0f1218"/>',
        '<text x="%d" y="24" fill="#e4e9f2" font-size="14">%s</text>' % (pad, title),
    ]
    for i in range(len(xy)):
        color = palette[int(labels[i]) % len(palette)]
        lines.append(
            '<circle cx="%.1f" cy="%.1f" r="3.2" fill="%s" fill-opacity="0.85"/>'
            % (sx(xs[i]), sy(ys[i]), color)
        )
    lines.append("</svg>")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))


def cluster(args) -> Dict:
    rows = load_features(args.features)
    if not rows:
        raise RuntimeError("Empty features CSV: %s" % args.features)

    os.makedirs(args.out, exist_ok=True)
    cols = list(CLUSTER_FEATURE_COLS)
    mat = to_matrix(rows, cols)
    z, mean, std = standardize(mat)
    x = apply_weights(z, cols, CLUSTER_FEATURE_WEIGHTS)

    n = len(rows)
    k_min = max(2, args.k_min)
    k_max = min(args.k_max, max(2, n // 3), 24)
    if args.k > 0:
        k_list = [min(args.k, n)]
    else:
        k_list = list(range(k_min, k_max + 1))

    search = []
    best = None
    for k in k_list:
        labels, centers, inertia = kmeans(x, k, seed=args.seed)
        sil = silhouette_approx(x, labels)
        # prefer balanced clusters: penalty on tiny clusters
        sizes = Counter(int(v) for v in labels)
        min_size = min(sizes.values())
        score = sil - 0.02 * max(0, 3 - min_size) - 0.01 * abs(math.log((k + 1) / 9.0))
        entry = {
            "k": k,
            "inertia": round(inertia, 4),
            "silhouette": round(sil, 4),
            "score": round(score, 4),
            "sizes": dict(sorted(sizes.items())),
            "min_size": min_size,
        }
        search.append(entry)
        if best is None or entry["score"] > best["score"]:
            best = entry
            best_pack = (labels, centers, inertia, sil)

    assert best is not None
    labels, centers, inertia, sil = best_pack
    k_star = int(best["k"])

    # distances to assigned center
    d2 = ((x - centers[labels]) ** 2).sum(axis=1)
    dist = np.sqrt(d2)

    templates = build_templates(rows, labels)
    assigned_rows = []
    for row, lab, di in zip(rows, labels, dist):
        tid = "T%02d" % int(lab)
        out = dict(row)
        out["template_id"] = tid
        out["cluster_index"] = int(lab)
        out["template_dist"] = round(float(di), 4)
        assigned_rows.append(out)

    templates_path = os.path.join(args.out, "templates.json")
    assign_path = os.path.join(args.out, "buildings_with_template.csv")
    report_path = os.path.join(args.out, "cluster_report.json")
    svg_path = os.path.join(args.out, "cluster_overview.svg")

    with open(templates_path, "w", encoding="utf-8") as f:
        json.dump(
            {
                "phase": "P2",
                "k": k_star,
                "feature_cols": cols,
                "feature_weights": CLUSTER_FEATURE_WEIGHTS,
                "templates": templates,
            },
            f,
            ensure_ascii=False,
            indent=2,
        )

    fieldnames = list(assigned_rows[0].keys())
    with open(assign_path, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames)
        w.writeheader()
        w.writerows(assigned_rows)

    xy = pca2(x)
    svg_scatter(
        svg_path,
        xy,
        labels,
        title="P2 templates K=%d  n=%d  sil=%.3f (TIF region)" % (k_star, n, sil),
    )

    report = {
        "phase": "P2",
        "scope": "TIF-region buildings from P1 features",
        "n_buildings": n,
        "suggested_k": k_star,
        "silhouette": round(sil, 4),
        "inertia": round(inertia, 4),
        "search": search,
        "template_sizes": {t["template_id"]: t["count"] for t in templates},
        "note": (
            "suggested_k is a starting point for 'how many effective geometric templates'. "
            "Inspect templates.json prototypes + cluster_overview.svg before freezing a library."
        ),
        "outputs": {
            "templates": templates_path,
            "assignments": assign_path,
            "report": report_path,
            "svg": svg_path,
        },
    }
    with open(report_path, "w", encoding="utf-8") as f:
        json.dump(report, f, ensure_ascii=False, indent=2)

    print("[P2] n=%d  suggested_k=%d  silhouette=%.3f" % (n, k_star, sil))
    for t in templates:
        p = t["prototype"]
        print(
            "  %s  n=%3d  %.1fx%.1fx%.1fm  aspect=%.2f  roof=%s"
            % (t["template_id"], t["count"], p["w_m"], p["d_m"], p["h_m"], p["aspect_ratio"], t["roof_color_mode"])
        )
    print("[P2] templates:", templates_path)
    print("[P2] assignments:", assign_path)
    print("[P2] svg:", svg_path)
    return report


def build_argparser():
    ap = argparse.ArgumentParser(description="P2 cluster geometric templates")
    ap.add_argument(
        "--features",
        default=r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\p1p2_tif_region\features_tif_region.csv",
    )
    ap.add_argument(
        "--out",
        default=r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\p1p2_tif_region",
    )
    ap.add_argument("--k", type=int, default=0, help="Force K; 0 = search k_min..k_max")
    ap.add_argument("--k-min", type=int, default=4)
    ap.add_argument("--k-max", type=int, default=16)
    ap.add_argument("--seed", type=int, default=20261203)
    return ap


def main(argv=None):
    args = build_argparser().parse_args(argv)
    cluster(args)
    return 0


if __name__ == "__main__":
    sys.exit(main())