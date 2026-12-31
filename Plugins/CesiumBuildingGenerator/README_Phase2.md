# CesiumBuildingGenerator · Phase 2 验证闭环

Phase 2 目标：把「HTML 原型里的 Cesium 数据源状态」替换为**真实 Cesium 3D Tiles 能力验证**，为 Phase 3 的建筑 Registry 提供可信输入。

对应方案文档第 6 节的 8 个验证点，全部在插件内可复现、可导出。

## 使用方式

1. 在关卡中放置并加载一个 `ACesium3DTileset`（白膜 / 建筑数据）。
2. 打开 `建筑立面生成器` 面板。
3. 点击顶栏 **扫描 Tileset**：
   - 遍历 `Tileset → 已加载 Tile → Primitive → EXT_mesh_features`
   - 读取 `EXT_structural_metadata` 属性表、属性名、类型
   - 检测建筑 ID 候选属性并做唯一性抽样
4. 在视口点击建筑（`视图拾取` 开启时）：
   - 输出 FeatureID、所属 Tile、Component、世界坐标
   - 展开该 Feature 的全部属性键值
5. 点击 **稳定性监测**：
   - 每 0.5s 采样已渲染 Tile
   - 记录 Tile 加载 / 卸载 / 内容变化
   - Tile 重新出现时比较 Feature 集签名，判定重载后 Feature ID 映射是否稳定
   - 对最近一次拾取的 Feature 重新读取属性，检测映射是否漂移
6. 点击 **导出报告**：
   - 生成 `Saved/CesiumBuildingGenerator/Phase2Report_<时间戳>.json`
   - 包含 8 点清单、Tile 明细、属性表、能力结论、稳定性统计、拾取结果

> 建议：先飞到目标建筑附近，等瓦片加载完成后再扫描 / 监测，效果最好。

## 8 个验证点与实现位置

| # | 验证点 | 实现 | 判定 |
|---|---|---|---|
| 1 | 一个 Tile 内是否有多栋建筑 | `ScanTile()` 统计每 Tile 的 Feature 数、Primitive 数；有建筑 ID 属性时进一步统计 `UniqueIds > 1` | `MultiFeatureTileCount` / `MultiBuildingTileCount` |
| 2 | Primitive 与建筑的关系 | 每个 Primitive 的 `FCesiumPrimitiveFeatures` + `FCesiumFeatureIdSet` | `PrimitivesWithFeatures / PrimitiveComponentCount` |
| 3 | EXT_mesh_features 是否可读 | `GetPrimitiveFeatures` / `GetFeatureIDSets` / `GetFeatureCount` | `bHasExtMeshFeatures`、`TotalFeatureIdsReported` |
| 4 | Feature ID 映射是否稳定 | 稳定性监测的重载签名比较 + 拾取 Feature 属性复核 | `ReloadMatched / ReloadMismatched`、`PickRevalidations / PickMismatches` |
| 5 | EXT_structural_metadata 是否可读 | `GetModelMetadata → GetPropertyTables → GetPropertyNames → GetValue` | `PropertyTableCount`、`PropertyCount`、属性列表 |
| 6 | Tile 卸载 / 重载 / LOD 是否稳定 | `SampleTiles()` + `UpdateStabilityMonitor()` | `LoadedEvents / UnloadedEvents / ChangedEvents`、`bReloadStable` |
| 7 | 是否支持 Feature 级显隐 | 能力探测与结论（Cesium 2.16.1） | `bSupportsActorFeatureHide / bSupportsPrimitiveHide / bSupportsMaterialMasking` |
| 8 | 不可行时的回退策略 | 生成推荐方案并写入报告 | `RecommendedFallback` |

## 数据结构

`CBGTilesetScanTypes.h`：

- `FCBGTileScanInfo`：Tile 级汇总（ID / LOD / 状态 / Primitive / Feature / 属性表 / 多建筑标记）
- `FCBGPropertyTableScanInfo`：属性表（名称 / Class / 行数 / 属性 / ID 候选 / 唯一性）
- `FCBGTileSample`：稳定性监测的轻量快照
- `FCBGStabilityMonitor`：监测状态 + 前后样本 + 首次出现签名
- `FCBGChecklistItem`：8 点清单单项
- `FCBGTilesetScanReport`：完整扫描报告

## 关键 API

- `ACesium3DTileset::GetTileset()` → `Cesium3DTilesSelection::Tileset`
- `Tileset::forEachLoadedTile()`、`Tile::getTileID()/getState()/getGeometricError()`
- `TileRenderContent::getRenderResources()` → `UCesiumGltfComponent` → Attached Primitive Components
- `UCesiumPrimitiveFeaturesBlueprintLibrary::GetPrimitiveFeatures/GetFeatureIDSets`
- `UCesiumModelMetadataBlueprintLibrary::GetModelMetadata/GetPropertyTables`
- `UCesiumPropertyTableBlueprintLibrary::GetPropertyNames/GetMetadataValuesForFeature`
- `UCesiumMetadataPickingBlueprintLibrary::GetPropertyTableValuesFromHit`
- `UCesiumMetadataValueBlueprintLibrary::GetString/GetValueType`

## Cesium 2.16.1 能力结论

- **没有** Actor / Component 级「按单个 Feature 显隐」API。
- 可以隐藏整个 Primitive / 整个 Tile。
- 只要存在 `EXT_mesh_features`，就可以在自定义材质中按 Feature ID 做遮罩（实验性，需要材质与 Feature ID 纹理配合）。
- 最稳妥的单栋替换路径是**离线按建筑拆分 3D Tiles**（每栋独立 Feature / Tile）。
- 因此 Phase 2 的结论不是「Feature 显隐已支持」，而是「已确认真实能力边界 + 已确定回退策略」。

### 推荐回退顺序

1. 离线按建筑拆分 3D Tiles（首选，可与白膜精确对齐）。
2. `EXT_mesh_features` 材质遮罩（实验性）。
3. 生成外壳遮挡白膜（不改 Cesium 数据，保底）。

## 阶段结论（真实数据验证 · 2026-12-04）

### 最终验证结果（Headless 真实扫描 `CBG.Phase2.Scan 20 quit`）

- 运行环境：UE 5.3.2 + Cesium for Unreal 2.16.1（BuildId 兼容），`-NullRHI -Unattended` 无头扫描。
- 扫描对象：3 个 `ACesium3DTileset` → `HefeiBuildingWhiteModel`（GlobalBuildingAtlas LoD1 Hefei clip）。
- 扫描产出：`tiles=1352 · prims=1349 · feat=0 · tables=0 · props=0 · idUnique=N/A`。
- 判定状态：`status=2 ScannedEmptyFeatures`。

### 深层数据诊断（关键发现）

排查 `E:/GBA/hefei_tiles/tileset.json`（177 KB，minified）与全部 `c_*.b3dm`：

- tileset JSON 中**不存在** `extensionsUsed` / `EXT_mesh_features` / `EXT_structural_metadata` / feature table / metadata 任何一类字段；
- b3dm 内部为普通 batch（`BATCH_LENGTH: 1`），glTF mesh 中亦**无** `featureTable`、`featureId` 等任何特征数据。

**结论：当前这批「真实」Hefei 建筑数据的切片缺少 Feature 元数据（EXT_mesh_features / property tables / structural metadata）。** 因此：

- EXT_mesh_features 可读性 → **数据侧不可用**（扫描器输出 `feat=0`，判定 FAIL 属预期）。
- Primitive ↔ 建筑关系、Feature ID 稳定性、结构化元数据、Feature 级显隐 → **N/A**（随数据补齐而恢复）。
- Tile 卸载/重载/LOD 稳定性 → 未启动监测（headless 无界面拾取/监测循环），留待数据具备 Feature 后复测。

### Phase 2 验收状态

- ✅ 扫描后端、报告结构、Checklist、能力结论、JSON 导出、控制台命令均已实现并编译通过。
- ✅ 真实 Tileset 扫描管线跑通（1352 tiles / 1349 prims 可枚举）。
- ✅ 关键负向结论验证：真实数据缺少 Feature → 落入离线回退策略。
- ⛔ 稳定性监测（项 6）、拾取复核（项 4）在 Feature 数据具备后复跑。
- ⛔ 待补齐真实 Feature 元数据后，重新跑一次扫描以关闭项 1–5、7。

## 清单状态含义

- `✓` 已验证通过
- `✕` 已验证但不满足
- `…` 尚未采样（例如未启动稳定性监测）

## 报告字段

顶层：`status / tileset / loadedTiles / primitivesWithFeatures / propertyTables / buildingIdsUnique / capability / checklist / tiles / stability / lastPick`

- `capability`：显隐能力结论与推荐回退
- `checklist`：8 点逐项 `passed / pending / detail`
- `tiles`：每个 Tile 的 Primitive、Feature、属性表、属性类型、ID 唯一性
- `stability`：样本数、加载/卸载/变化、重载匹配
- `lastPick`：FeatureID、Tile、Component、复核次数与不一致次数

## 已知限制

- 稳定性监测只在编辑器打开、面板存在时运行。
- 属性表 ID 唯一性检查默认每表最多抽样 4096 个 Feature；超大表会在报告中体现 `sampledFeatures`。
- 跨 Tile 的同名建筑 ID 不做全局去重（同一建筑可能因 LOD 出现在多个 Tile）。
- 详细 Tile / 属性表记录默认截断到前 192 个 Tile，避免一次扫描过慢。
