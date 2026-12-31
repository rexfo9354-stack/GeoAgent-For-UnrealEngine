# CBGExtraction P1 + P2 (TIF region first)

Offline Python pipeline for geometric template discovery.

## Scope (current)

- Keep the existing Shushan city / PCG scene untouched.
- Run only on buildings whose footprint centroid falls inside `D:\地图.tif`.
- SHP = geometry source; TIF = roof-assist features; clustering = geometric templates.

## Scripts

| File | Role |
|---|---|
| `cbg_geo.py` | Shared georef / OBB / feature column defs |
| `p1_extract_features.py` | P1 geometric + roof feature extract |
| `p2_cluster_templates.py` | P2 weighted K-Means → templates |
| `run_p1_p2_tif_region.py` | One-shot P1→P2 |

## Run

```bat
cd /d D:\UrealEngie\gameBaseFatapro\Tools\CBGExtraction
python run_p1_p2_tif_region.py
```

Optional:

```bat
python run_p1_p2_tif_region.py --k 8
python p1_extract_features.py --out D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\p1p2_tif_region
python p2_cluster_templates.py --k-min 4 --k-max 12
```

## Outputs

`Data/ShushanPCG/p1p2_tif_region/`

- `features_tif_region.csv` / `.json` — P1 features
- `preview_tif_region.jpg` — roof-color overlay
- `templates.json` — prototype W/D/H/aspect per TemplateId
- `buildings_with_template.csv` — each building → TemplateId
- `cluster_report.json` — suggested K + search curve
- `cluster_overview.svg` — 2D projection of clusters

## Next (not in this skeleton)

- Expand from TIF extent → full 62k SHP (geometry-only clustering; TIF as optional join)
- Feed `TemplateId` into CesiumBuildingGenerator registry / PCG DataTable
- Author `Content/Buildings` mesh library from top templates