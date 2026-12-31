# 蜀山区 shp → 3D Tiles — UE 5.3 加载说明

## 结论：能导入，但不是直接读 shp

UE 5.3（含 Cesium for Unreal 2.16.1）**不能直接读 `.shp`**。已把整套蜀山区 shp
离线转换成 3D Tiles，用 UE 已支持的 `Cesium3DTileset` 加载，效果一致。

## 关键：坐标系已验证为 WGS84（无需纠偏）

虽然这批数据来自 POI86，但实测：
- 所有图层 `.prj` = `GCS_WGS_1984`
- 拿 137 条同名道路与之前 Overpass 的真 WGS84 数据按 osm_id 比对，565 个采样点
  **中位偏移 0 米**（0.0000004°）→ 纯 WGS84，**不是 GCJ-02，不用纠偏**。

## 数据内容

| 文件 | 内容 | 顶点数 | 配色 |
|---|---|---|---|
| `roads.glb` | 7 类道路（快速路/一~三级/国道/省道/县道），按等级给宽 | 197,064 | 快速路红橙→支路灰 |
| `water.glb` | 水系面（176） | 19,710 | 蓝色半透明 0.75 |
| `green.glb` | 绿地/公园（绿色区域 312 + 绿地 47），按 park/grass/meadow 分类 | 21,759 | 绿色半透明 0.6 |
| `tileset.json` | 入口，root 带 ECEF transform | — | 3 子图层 |

- 原点：lon 117.07166 / lat 31.87563
- 覆盖范围：约 ±19km（实际是合肥主城区大范围，比蜀山区大很多）
- 基准高度 35m + 路面 2.5m / 水面 1m / 绿地 1.8m；被地形盖住就调大脚本
  `HEIGHT_BASE` 重跑

## 在 UE 5.3 里加载

1. 把整个 `output_3dtiles_shushan` 文件夹复制到 `Content/CesiumData/`
2. 关卡加 `Cesium3DTileset`（选中 World Terrain → Add Component → 搜 "Cesium 3D Tileset"）
3. 组件设置：
   - **Source** = `From Url`
   - **URL** = `/Game/CesiumData/output_3dtiles_shushan/tileset.json`
4. 确认 CesiumGeoreference 原点在合肥（lon 117.07 / lat 31.88 附近）
5. 视口飞到合肥查看

## 建筑层（可选，需单独生成）

`蜀山区_建筑_百度.shp` 有 62,904 栋带 height 的建筑。因量很大，默认未包含，
避免一次加载卡顿。需要时：

```
python shp_to_3dtiles.py
```

（去掉 `--no-buildings` 参数，会额外生成 `buildings.glb` 并加入 tileset。）
建筑被拉伸为带高度的棱柱（屋顶+墙面），高度取自 shp 的 `height` 字段。

## 排错

- **URL 打不开**：放 Content 下用 `/Game/...`；或 `python -m http.server 8000`
  后 URL 填 `http://localhost:8000/tileset.json`
- **位置不对**：确认 CesiumGeoreference 原点；3D Tiles 的 transform 已含 ECEF
- **被地形盖住**：调大脚本 `HEIGHT_BASE` 重跑

## 转换脚本

`Tools/POI86_Hefei_Pipeline/shp_to_3dtiles.py`（依赖 pyshp，本机已装）。
数据源：`E:\_UE5课件\地理空间数字云poi86.com\蜀山区shp\`

## 合规提醒

数据来自 POI86（高德系），商用需核对授权；`osm_id`/`fclass` 字段表明部分源自 OSM，
若含 OSM 数据需遵守 ODbL 署名。
