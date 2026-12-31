# -*- coding: utf-8 -*-
"""Run P1 then P2 for buildings inside D:\\地图.tif."""
from __future__ import annotations

import argparse
import os
import sys

from cbg_geo import SHP_DEFAULT, TIF_DEFAULT
import p1_extract_features
import p2_cluster_templates


def main():
    ap = argparse.ArgumentParser(description="P1+P2 pipeline for TIF-region buildings")
    ap.add_argument("--tif", default=TIF_DEFAULT)
    ap.add_argument("--shp", default=SHP_DEFAULT)
    ap.add_argument(
        "--out",
        default=r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\p1p2_tif_region",
    )
    ap.add_argument("--k", type=int, default=0, help="Force cluster K; 0=auto search")
    ap.add_argument("--k-min", type=int, default=4)
    ap.add_argument("--k-max", type=int, default=16)
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    print("===== P1 feature extract (TIF region) =====")
    p1_args = p1_extract_features.build_argparser().parse_args(
        ["--tif", args.tif, "--shp", args.shp, "--out", args.out]
    )
    p1_extract_features.extract(p1_args)

    print("\n===== P2 cluster templates =====")
    features = os.path.join(args.out, "features_tif_region.csv")
    p2_argv = [
        "--features", features,
        "--out", args.out,
        "--k-min", str(args.k_min),
        "--k-max", str(args.k_max),
    ]
    if args.k > 0:
        p2_argv += ["--k", str(args.k)]
    p2_args = p2_cluster_templates.build_argparser().parse_args(p2_argv)
    p2_cluster_templates.cluster(p2_args)
    print("\nDone. Outputs in:", args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())