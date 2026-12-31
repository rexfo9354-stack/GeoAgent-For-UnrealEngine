# 合肥路网/水系 3D Tiles — UE 5.3 加载说明

## 为什么是 3D Tiles 而不是 GeoJsonDocumentRasterOverlay

你的项目是 **UE 5.3 + Cesium for Unreal 2.16.1**。`CesiumGeoJsonDocumentRasterOverlay`
组件从 **v2.18.0** 才有，而 v2.18.0 起 Cesium 官方**移除了对 UE 5.3 的支持**
（最低要求 UE 5.4）。所以 UE 5.3 上无法使用该组件。

本方案把 GeoJSON 离线转成 **3D Tiles 1.1**（GLB content），用 2.16.1 已支持的
`Cesium3DTileset` 加载，效果一样：矢量贴地形、带样式配色、无需联网、无需 ion。

## 数据

| 文件 | 内容 | 配色 |
|---|---|---|
| `roads.glb` | 道路线（按等级给宽度） | 高速橙 / 主干黄 / 次干绿 / 支路灰 |
| `waterways.glb` | 河流线 | 深蓝，8m 宽 |
| `water.glb` | 水面（巢湖等） | 蓝色半透明 alpha=0.75 |
| `tileset.json` | 3D Tiles 入口 | 根节点带 ECEF transform |

- 范围：合肥主城区局部 lon 117.17–117.33, lat 31.70–31.86（约 15×17km）
- 坐标系：源数据 WGS84 → 已转 ECEF 局部坐标（原点 lon 117.28164 / lat 31.76945）
- 高度：基准 35m + 路面 2m / 河 1.5m / 水面 1m；若发现被地形盖住或悬空，
  改 `geojson_to_3dtiles.py` 里的 `HEIGHT_BASE` 重跑

## 在 UE 5.3 里加载（一次操作）

1. 把整个 `output_3dtiles` 文件夹复制到项目 `Content/CesiumData/` 下
   （放 Content 内最稳妥，避免 file:// 权限问题）
2. 在关卡里选中 **Cesium World Terrain** → Add Component → 搜 **Cesium 3D Tileset**
   （或直接拖一个 `Cesium3DTileset` Actor 到关卡）
3. 选中该组件/Actor，Details 面板里：
   - **Source** = `From Url`
   - **URL** = `/Game/CesiumData/output_3dtiles/tileset.json`
     （这是 UE 内容路径；也可用 `file:///D:/.../output_3dtiles/tileset.json`）
4. 设置 **CesiumGeoreference** 的原点到合肥（lat 31.76945, lon 117.28164）
   —— 若场景里已有 Georeference 且原点已在合肥，跳过
5. 视口飞到合肥，看路网/水系是否贴地形显示

## 若加载失败排查

- **URL 打不开**：先把 `output_3dtiles` 放到 Content 下用 `/Game/...` 路径；
  或起本地 HTTP 服务（`python -m http.server 8000`），URL 填 `http://localhost:8000/tileset.json`
- **看不到 / 位置不对**：确认 CesiumGeoreference 原点在合肥附近；3D Tiles 的
  transform 已含 ECEF，Georeference 只决定 UE 世界坐标的落点
- **被地形盖住**：调大脚本里的 `HEIGHT_BASE`（如 45）重跑
- **颜色不对**：GLB 用顶点色，材质 `baseColorFactor` 为白色，一般正常；
  若材质系统差异导致偏色，可在 GLB 材质里直接写死颜色

## 重新生成

```
python D:\UrealEngie\gameBaseFatapro\Tools\POI86_Hefei_Pipeline\geojson_to_3dtiles.py
```
零依赖（纯标准库），输入读 `output_geojson/*.geojson`。

## 后续扩展

测试通过后，可复用 `query_core.overpass` 分块取合肥全市数据，再跑
`osm_to_shp.py` → `shp_to_geojson.py` → `geojson_to_3dtiles.py` 全链路。
公园绿地可从 OSM `leisure=park` / `landuse=grass` 提取，按同样方式成一图层。
