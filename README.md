# GeoAgent for Unreal Engine

> 基于 **Unreal Engine 5.3.2** 的地理空间数字孪生与 AI 协同开发工程（项目名 `gameBase` / GeoAgent）。

GeoAgent 把 **Cesium 真实地理场景、三维城市建筑、植被/道路程序化工具、Pixel Streaming Web 业务大屏、AI 编辑器执行层** 集成在同一个 UE 工程中，用于构建城市级 / 园区级数字孪生应用，并支持通过 AI / MCP 在编辑器内自动完成资产与场景操作。

---

## 目录

- [项目背景](#项目背景)
- [解决什么问题](#解决什么问题)
- [达到什么效果](#达到什么效果)
- [界面预览](#界面预览)
- [技术架构](#技术架构)
- [仓库结构](#仓库结构)
- [提交范围说明](#提交范围说明)
- [如何使用](#如何使用)
- [适用版本](#适用版本)
- [依赖与外部插件](#依赖与外部插件)
- [已知限制与注意事项](#已知限制与注意事项)
- [相关文档](#相关文档)

---

## 项目背景

传统 UE 数字孪生项目通常面临三个割裂：

1. **地理数据与 UE 场景割裂**：Cesium 3D Tiles、白膜建筑、道路/水系矢量数据、POI 等真实 GIS 数据难以与 UE 的材质、光照、后处理和交互体系打通。
2. **三维场景与 Web 业务系统割裂**：业务大屏需要控制相机飞行、模型高亮/拆解、楼层炸开、测量、图层筛选、设备状态、气象环境等，但 UE 缺乏统一的业务指令协议。
3. **内容生产与 AI 工具链割裂**：建筑立面生成、植被种植、道路生成、POI 标注等大量依赖重复手工操作；AI 无法直接驱动 UE 编辑器完成资产创建与场景修改。

GeoAgent 以 `gameBase` 为核心工程，围绕 **合肥 / 蜀山 / 大蜀山** 等真实地理场景，将 GIS 数据管线、UE 运行时业务框架、编辑器生产工具和 AI 执行层组合为一套可复用的数字孪生底座。

---

## 解决什么问题

| 痛点 | GeoAgent 的解决方式 |
| --- | --- |
| 真实经纬度地形上不能直接使用 UE 默认的本地 Landscape/Foliage 工作流 | 基于 Cesium for Unreal Georeference + 3D Tiles，提供经纬度采样、贴地和世界坐标转换 |
| Cesium 白膜 Tileset 缺少 `EXT_mesh_features`，无法定位或替换单栋建筑 | `CesiumBuildingGenerator` 提供 Tileset 能力扫描、Registry、建筑壳体重建（Procedural Mesh，如 `B030_Base`）和立面生成面板 |
| 在真实地形上大面积种树容易悬空、埋地、种到屋顶/路面/水面 | `FoliageBrush`（`CesiumVegetation`）支持多边形/矩形/线段选区、密度采样、Cesium 高程贴地、建筑/道路/水域排除、HISM 实例化 |
| Web 大屏与 UE 场景只能单向播放视频，业务无法联动 | 自定义 UDT 业务协议：Web 通过 Pixel Streaming DataChannel 发送 JSON `actionType + params`，UE 端 Dispatcher 路由到 Handler 并回传事件 |
| 模型点击、POI 查找、设备状态、告警、气象、楼层拆解等业务能力分散 | 统一 EntityId / POI 组件、UDTEntityRegistry、Action Handler 体系，以及 Web 侧业务大屏和 GIS 助手 |
| 道路、路口、标线等道路资产制作效率低 | 集成 `RoadBuilder` 插件，支持样条道路、车道、标线、OSM 可视化等 |
| AI 只能给建议，不能真正操作 UE 编辑器 | `AIUEBridge` 把 UE Editor API 封装为 HTTP 工具层，可经 Python MCP/Web GUI/Ollama 调用，完成资产、蓝图、Widget、输入、Gameplay 等操作 |
| GIS / OSM / POI 原始数据难以进入 UE | 提供 `Tools/POI86_Hefei_Pipeline`、`Tools/CBGExtraction`、`Tools/MagSurvey` 与 `Data/ShushanPCG` 等数据转换与 PCG 数据资产 |

---

## 达到什么效果

### 1. Web 数字孪生业务大屏

- 浏览器通过内置 Pixel Streaming 播放器观看 UE 实时画面。
- 大屏内置业务面板，可控制：
  - **相机**：`FLY_TO`、`TOP_DOWN / BIRDEYE`、`FLY_TO_CURSOR`、`RESET / HOME`、轨道相机参数调整；
  - **模型**：选中、高亮（常亮/闪烁/描边/特效）、拆解、图层显示隐藏、楼层炸开/抽屉抽出；
  - **POI**：分类筛选、搜索、双击飞行、关联模型显示/隐藏、设备运行状态更新；
  - **测量**：垂直距离、面积、清除、取消；
  - **业务**：设备详情、告警处理、检修、故障模拟、应急预案、路径渲染、实时位置、站点范围渲染、作业管控俯视平面图推流；
  - **环境**：昼夜、天气预设、雨雪雾风雷等。
- 大屏整合 `scene2.html`、设备树、GIS 地图停靠面板、AI GIS 助手（“智航”），共用同一条像素流和 `window.sendAction` 通道。

### 2. UE 编辑器生产工具

| 工具 | 入口 | 效果 |
| --- | --- | --- |
| **FoliageBrush**（CesiumVegetation） | `Shift+3` | 在 Cesium 卫星地形上绘制多边形/矩形/线段区域，按密度种树，自动贴地与排除建筑/道路/水域，HISM 批量写入 |
| **Building Facade Studio**（CesiumBuildingGenerator） | `Shift+4`（Window → 建筑立面生成器） | 白膜建筑列表、Tileset 扫描验证、稳定性监测、立面/分件参数、B030 等建筑壳体运行时生成与回滚、报告导出 |
| **RoadBuilder** | 编辑器 Mode / 插件面板 | 基于样条与 OSM 的道路、车道、标线、附属设施生成 |
| **POI / UDT 设置面板** | Window 菜单标签页 | POI 标记文字/图标/分类、绑定相机、UDT 实体属性批量编辑、选择描边与路径材质配置 |
| **AIUEBridge** | 编辑器内 HTTP 服务 (`:8765` / 当前配置 `:18765`) | 28+ 工具：资产扫描、蓝图读取/创建/编译、Widget、Enhanced Input、GameMode 配置、Cursor 上下文导出等 |
| **建筑壳体试验** | `CBG.B030.Apply` 控制台命令 | 从真实 `FCBGBuildingRecord` 生成 `<Id>_Base` 壳体，已验证 B030 生成约 `85.35 × 65.78 × 97.20 m` 程序化网格 |

### 3. GIS 数据与场景资产

- 提供合肥/蜀山区域的 OSM 样例数据、POI86 转换管线（SHP / GeoJSON / 3D Tiles / GLB）。
- 提供大蜀山物探/地磁数据构建脚本与面板桥接。
- 提供蜀山 PCG 建筑数据（行数据、点云 bin、航拍参考图、PCG 节点名称表）。
- 工程内已有可运行的 `GameMap` 关卡、Pixel Streaming 编码参数（H264 / 4K 高码率 / 低延迟）和 UDT 业务蓝图示例。

---

## 界面预览

以下截图展示的是 **GeoAgent Web 数字孪生业务大屏（地磁导航孪生）** 的实际运行效果。大屏由 Web 端通过 Pixel Streaming 实时接收并显示 UE 三维场景画面，同时利用 DataChannel 上的 UDT 业务协议与 UE 侧进行双向联动：业务面板可以驱动相机飞行、图层显隐、色面渲染、任务执行和演练控制，UE 场景中的设备状态、告警和空间天气也会实时回传到面板。整体界面采用深色科技风格，顶部为标题与设备检索栏，左右两侧为业务信息面板，底部提供 **GIS 磁图、任务作业、立体巡视、磁场演练、资料产品、智能决策** 六大业务入口，并集成"智航"AI 助手。

### 1. 首页 · 地磁导航态势

![首页 · 地磁导航态势](Design/screenshots/01-dashboard-overview.png)

首页以校园与山地实景三维场景为背景，集中展示地磁导航业务态势：左侧显示工作台运行状态、空间天气（温度、湿度、风速、雨量）、实时磁测数据（机组轴承温度与有功/通量曲线）以及终端与网关在线情况；右侧展示磁图产品覆盖统计（交流/直流管线及监测管的长度与数量）、磁力设备终端在线率、廊道环境状态和分级告警中心；顶部支持按磁力设备快速检索。该页可作为整个系统的总览入口。

### 2. GIS 磁图 · 磁图产品台账

![GIS 磁图 · 磁图产品台账](Design/screenshots/02-gis-magnetic-catalog.png)

进入 GIS 磁图后，左侧面板提供磁图产品台账，支持按"磁图 / 图层 / 回放 / 监控"分类查看，可按产品名称和状态筛选，并展示运行统计、版本记录、区域树及定位色面、定位图层等操作；右侧工具栏支持航迹回放、终端设备、色面 σ、经纬格网、高度标注、磁场曲线等图层显隐，并可切换飞行、色面、剖面、白膜等场景模式。面板与三维场景联动，实现磁图产品的检索、定位与可视化分析。

### 3. 任务作业 · 航线作业俯视

![任务作业 · 航线作业俯视](Design/screenshots/03-route-overview.png)

任务作业页聚焦航线规划与俯视监控：左侧以航拍/卫星底图呈现"任务航线 · 俯视总览"，支持点击区域定位三维场景，并可切换至 UE 俯视推流视角；右侧同步显示磁图覆盖、磁力设备状态与告警中心。通过将俯视平面图与实时三维场景结合，便于作业人员掌握航线走向、覆盖范围及现场设备情况。

### 4. 立体巡检 · 飞行任务方案

![立体巡检 · 飞行任务方案](Design/screenshots/04-inspection-mission-plan.png)

立体巡检页围绕巡检任务的全流程管理：左侧展示飞行任务方案统计（方案总数、可执行、今日计划）、方案类型筛选与任务列表（支持无人机巡视、机器人巡视等不同方案的一键执行），并显示当前磁测任务（如人工漫游）的任务进度、点位状态及历史任务结果；右侧提供航点覆盖统计（总覆盖率、已巡点位及 I/II/III 类点位覆盖情况）与告警列表，支持告警一键确认，实现巡检任务的执行、跟踪与闭环处置。

### 5. 磁场演练 · 演练科目

![磁场演练 · 演练科目](Design/screenshots/05-drill-subjects.png)

磁场演练页用于组织磁测业务演练：左侧显示演练环境（空间天气实况）并列出演练科目，包括 **静日标定、磁暴对照、航线复飞** 等，每项科目均提供进入入口及适用条件说明；右侧展示演练态势（未消告警、严重告警、紧急告警、终端在线数）和演练检查项（空间天气同步状态、磁暴窗口状态、三维场景交互状态）。该页将演练流程、环境条件与实时场景结合，支持开展可交互的磁测应急演练。

### 6. 资料产品 · 地磁资料与产品库

![资料产品 · 地磁资料与产品库](Design/screenshots/06-archive-library.png)

资料产品页以弹窗形式提供 **地磁资料与产品库**，汇集映射数据中心、磁图产品库与航点照片等资料。支持按工程阶段（初设、采购、施工、竣工、转运）和文件名称检索，展示文件名称、上传时间、关联设备，并提供单个下载、批量下载与在线预览（PDF、DOCX、DWG 等格式），形成地磁业务资料的统一归档与检索入口。

### 7. 智能决策 · 磁测健康

![智能决策 · 磁测健康](Design/screenshots/07-intelligent-decision-health.png)

智能决策页面向磁测数据质量与作业决策：左侧提供磁图质量与任务进度两个维度，汇总磁图质量结果，结合空间天气与漂移（Kp 指数、观测值）辅助判断外界地磁活动对作业的影响；右侧展示 **磁测健康** 评估（健康指数、健康等级刻度、在线终端、执行任务、现行磁图）、未消告警统计（一般/严重/紧急/故障终端）以及作业建议。该页将磁测质量、空间天气、设备与告警信息整合为可执行的决策参考。

---

## 技术架构

### 总体分层

```text
┌────────────────────────────────────────────────────────────────────────────┐
│  Web 业务与 AI 层                                                          │
│  Pixel Streaming 前端 (TS)  │  scene2.html 业务大屏  │  GIS 助手 / 大屏面板 │
│  AIUEBridge mcp_server (Python/FastAPI) / Web GUI / CLI / MCP             │
└───────────────┬───────────────────────────────┬────────────────────────────┘
                │ WebRTC 视频 + DataChannel JSON │ HTTP JSON (:8765/:18765)
┌───────────────▼───────────────────────────────▼────────────────────────────┐
│  UE 运行时层 (gameBase)                                                    │
│  BPC_Pawn 轨道相机 / 飞行 / 拾取 / 测量                                     │
│  UDTCommunicationSubsystem → UDTDispatcher → Action Handlers                │
│    View / Select / Model / Building / Measure / Plan / Realtime / Ops / Spatial │
│  UDTEntityRegistry · UDTEntityComponent · POIActor · POIBoundCamera         │
│  PathSplineActor / PathFollower · PlanViewCaptureService · BuildingFloorService │
│  UDTWeatherBridge · SelectionOutline · ScreenLog                            │
└───────────────┬────────────────────────────────────────────────────────────┘
                │
┌───────────────▼────────────────────────────────────────────────────────────┐
│  UE 编辑器层                                                               │
│  gameBaseEditor（POI / UDT / 路径设置面板、材质工厂）                       │
│  CesiumBuildingGenerator（BuildingFacade Studio）                          │
│  CesiumVegetation / FoliageBrush（子模块）                                 │
│  RoadBuilder · AIUEBridge · Megascans 诊断插件                             │
└───────────────┬────────────────────────────────────────────────────────────┘
                │
┌───────────────▼────────────────────────────────────────────────────────────┐
│  地理与数据层                                                              │
│  Cesium for Unreal 2.16.x (Georeference / 3D Tiles / World Terrain)        │
│  Content 资源 · Data/ShushanPCG · Tools 转换管线 · Scripts UE Python 脚本  │
└────────────────────────────────────────────────────────────────────────────┘
```

### 核心模块

| 模块 | 路径 | 职责 |
| --- | --- | --- |
| Runtime 模块 | `Source/gameBase` | 轨道相机、POI、UDT 通信与业务 Handler、测量、路径巡航、机载预览、平面图推流、楼层服务、天气桥接 |
| Editor 模块 | `Source/gameBaseEditor` | Slate 设置面板（POI、UDT、路径）、相机预览、材质生成、编辑器细节定制 |
| Building Facade Studio | `Plugins/CesiumBuildingGenerator` | Cesium Tileset 特征扫描、建筑 Registry、立面风格/分件、程序化壳体、预览世界与报告 |
| FoliageBrush | `Plugins/CesiumVegetation`（Git 子模块） | Cesium 地形植被选区、贴地、排除与 HISM 种植 |
| AIUEBridge | `Plugins/AIUEBridge` | UE 编辑器 AI 执行层、HTTP 工具服务、Python MCP 桥接与 Web 控制台 |
| RoadBuilder | `Plugins/RoadBuilder-master` | 样条/OSM 道路与标线生成 |
| Web 控制台 | `Web/pixelstreaming` | Pixel Streaming 前端、业务大屏合并、GIS 与设备树面板 |
| 数据与工具 | `Data/`, `Tools/`, `Scripts/`, `Web/{yewusitong,MagSurvey_Dashushan,ShushanPCG}` | GIS/POI/PCG/物探数据与批处理脚本 |

### UDT 业务通信协议

Web 侧通过 `pixelStreaming.emitUIInteraction(...)` 发送 JSON，UE 侧 `UUDTCommunicationSubsystem::HandleIncomingMessage()` 接收，`UUDTDispatcher` 根据 `actionType`（兼容旧 `cmd`）路由到对应 Handler，并将结果以 `ACTION_RESULT` 或业务事件回传。

```json
{
  "actionType": "VIEW_CONTROL",
  "params": {
    "viewType": "FLY_TO",
    "targetId": "Building_A",
    "distance": 1200
  }
}
```

主要动作类型（定义见 `Source/gameBase/UDT/UDTTypes.h`）：

- `VIEW_CONTROL`、`SCENE_BOOKMARK`
- `ELEMENT_SELECT`、`MODEL_HIGHLIGHT`、`MODEL_DISASSEMBLE`、`MODEL_LAYER`
- `BUILDING_FLOOR`、`MEASURE`
- `LABEL_MANAGE`、`POI_OVERLAY`、`DEVICE_STATUS`、`DEVICE_DETAIL`
- `ALARM_HANDLE`、`MAINTENANCE`、`FAULT_SIMULATE`、`EMERGENCY_HANDLE`
- `SCOPE_RENDER`、`POINT_OPERATE`、`PATH_RENDER`、`REAL_TIME_POS`
- `PLAN_CAPTURE`、`SCENE_EXTEND`、`RESOURCE_RELEASE`

场景对象通过 `UUDTEntityComponent` 的 `EntityId` 与 Web 侧 `targetId` 对应，并可由 `UDTEntityRegistry` 自动注册飞行目标。

---

## 仓库结构

```text
gameBaseFatapro/
├── gameBase.uproject              # UE 工程入口（主模块 gameBase / gameBaseEditor）
├── .gitignore                     # 排除 Content、Binaries、Intermediate、Saved 等
├── RebuildEditor.bat              # 强制重建 Editor 目标并修复 modules 文件
├── FixModules.bat                 # 一键清理热重载补丁并重建
├── Config/                        # 工程、输入、渲染、Pixel Streaming、POI 分类配置
├── Source/
│   ├── gameBase/                  # 运行时模块（相机 / UDT / POI / 测量 / 路径 / 推流）
│   └── gameBaseEditor/            # 编辑器模块（Slate 面板 / 材质工厂）
├── Plugins/
│   ├── AIUEBridge/                # AI 执行层插件 + mcp_server（Python）
│   ├── CesiumBuildingGenerator/   # Building Facade Studio
│   ├── CesiumVegetation/          # FoliageBrush（Git 子模块 → FoliageBrush 仓库）
│   ├── RoadBuilder-master/        # RoadBuilder 道路插件
│   ├── WebSocketServer/           # WebSocket Server 插件
│   ├── BlueprintWebSocket_5.3/    # 蓝图 WebSocket 节点
│   └── MegascansUE53Compatibility/# Megascans 资源诊断工具
├── Web/
│   ├── pixelstreaming/            # TS 前端 + 业务大屏 scene2 + 静态服务
│   ├── yewusitong/                # 业务大屏历史/独立版本
│   ├── MagSurvey_Dashushan/       # 大蜀山物探前端页面
│   └── ShushanPCG/                # 蜀山 PCG 相关数据/页面
├── Data/                          # 蜀山 PCG 行数据、点云、航拍参考等
├── Tools/                         # POI86/OSM → SHP/GeoJSON/3D Tiles、CBG 提取、物探脚本
├── Scripts/                       # UE Python 自动化脚本（场景布置、建筑生成、材质、验证）
├── Design/                        # 截图与设计资源（screenshots/ 为 README 界面预览图）
└── Docs / 根目录说明文档           # 功能实现记录、POI 变更、B030 指南等
```

> **重要**：`/Content/` 约 9GB 的二进制资产（地图、蓝图、第三方美术资源）**不在 Git 仓库中**，`.gitignore` 已明确排除。克隆后需要从本地备份或发布包恢复 `Content/`，否则工程可以编译，但关卡、蓝图、材质和大部分示例资产不可用。

---

## 提交范围说明

当前仓库跟踪约 1250 个文件，遵循"**只提交源码、配置、文档与可复现的数据/脚本，不提交本机生成物和大体积二进制资产**"的原则。以下为已提交与未提交内容的明细及原因。

### 已提交到 GitHub 的内容

| 类别 | 路径 / 示例 | 说明 |
| --- | --- | --- |
| UE 工程与配置 | `gameBase.uproject`、`Config/`、`.gitmodules`、`.gitignore`、`.vsconfig` | 工程入口、输入/渲染/Pixel Streaming/POI 等配置 |
| C++ 源码 | `Source/gameBase/`、`Source/gameBaseEditor/` | 运行时模块（相机、UDT、POI、测量、路径、推流）与编辑器模块 |
| 插件源码 | `Plugins/AIUEBridge/`、`CesiumBuildingGenerator/`、`RoadBuilder-master/`、`WebSocketServer/`、`BlueprintWebSocket_5.3/`、`MegascansUE53Compatibility/` | 插件 C++/Python/资源与说明文档（部分编译产物已被忽略） |
| 子模块指针 | `Plugins/CesiumVegetation` | 主仓库只记录指向 FoliageBrush 仓库的提交指针（当前 `2e23c1b`），源码在独立仓库 |
| Web 前端 | `Web/pixelstreaming/` 的 TS 源码、业务大屏 HTML/JS、`serve_dist.py`、`start_panel.bat`、打包后的 `dist/` | 含 `vendor/` 下已解压的 Pixel Streaming 前端/信令源码，未提交的只是 `node_modules`、日志和压缩包 |
| 数据与工具 | `Data/`、`Tools/`、`Scripts/`、根目录 OSM/JSON/HTML 数据 | 蜀山 PCG 数据、POI86/OSM 转换管线、物探工具、UE Python 自动化脚本 |
| 文档与设计资源 | `README.md`、`Design/`（含 `screenshots/` 预览图）、根目录说明文档 | 项目说明、界面预览截图、变更记录、设计资源 |
| 参考资料 | `UE5_DigitalTwin_AI_Engineering_Framework_Reference/` | 框架参考文档 |
| 构建/修复脚本 | `RebuildEditor.bat`、`FixModules.bat` 等 | 用于重建 Editor 目标、修复 modules 文件 |

### 未提交到 GitHub 的内容（已被 `.gitignore` 排除）

| 类别 | 路径 / 文件 | 未提交原因 |
| --- | --- | --- |
| 二进制内容资产 | `Content/`（约 9GB） | 地图、关卡、蓝图、材质、第三方美术资源体积远超 GitHub 仓库建议上限（单文件 100MB / 仓库容量限制）；且部分资源有独立授权，克隆后需本地恢复 |
| UE 编译与运行产物 | `Binaries/`、`Intermediate/`、`DerivedDataCache/`、`Saved/`（约 1.4GB） | 可由 UE 编译/运行时自动重新生成；含本机日志、缓存、自动保存与平台相关文件，不应入库 |
| IDE / VS 产物 | `.vs/`、`*.sln`、`*.suo`、`*.user`、`*.pdb`、`*.VC.db` 等 | Visual Studio 会按本机环境重新生成，不适合跨机器共享 |
| 前端依赖与构建缓存 | `Web/pixelstreaming/node_modules/`（约 110MB）、信令服务器 `node_modules/`、`__pycache__/`、`*.pyc`、`.workbuddy/` | 可通过 `npm install` / Python 运行自动重建，体积大且与平台相关 |
| 运行日志与临时文件 | `*.log`、`Saved/Logs/`、`.vs/` 等 | 运行期产物，随环境变化；仅用于本机排障 |
| 本地数据缓存 | `cesium-request-cache.sqlite*`（约 1GB） | Cesium 请求缓存，可重新下载生成，且体积大 |
| 压缩包 | `*.zip`（`UE5_DigitalTwin_AI_Engineering_Framework_Reference.zip`、`Plugins/BlueprintWebSocket_5.3.zip`、`Web/pixelstreaming/vendor/UE5.3-1.0.7.zip` 等） | 解压后内容或可由网络重新获取；避免重复入库 |
| 密钥与本地环境 | `.env`、`.env.*`、`*.pem`、`*.key`、`*.pfx`、`*.p12` | 含本机账号/密钥/端口配置，禁止提交；注意 `.env.example` 当前也被 `.env.*` 规则忽略，如需提供模板可调整 `.gitignore` 或 `git add -f` |
| 子模块本地改动 | `Plugins/CesiumVegetation` 工作区修改 | 该目录是独立 Git 仓库（FoliageBrush），主仓库只跟踪提交指针；插件改动应先在子模块仓库提交推送，再更新主仓库指针 |
| 外部依赖 | Cesium for Unreal 2.16.x、VaRest、JsonBlueprintUtilities、DTSubsystem、第三方美术资源等 | 来自市场/外部安装或仅存在于本地 `Content/`，受授权与体积限制未纳入仓库，需按"依赖与外部插件"章节自行安装 |

### 补充说明

- 在本地执行 `git status` 时，除 `Plugins/CesiumVegetation` 的子模块改动外，其余未显示的文件均已被 `.gitignore` 排除；如新增了应提交的文件但被忽略，可使用 `git check-ignore -v <file>` 查看触发的规则。
- 根目录下 `build_log.txt`、`build_out.txt`、`ue_build_log.txt` 等少量历史构建文本是在初始提交时一并提交的（当时尚未加入 `*.log` 忽略规则），目前仍处于跟踪状态；后续新增的 `*.log` 不会再被提交，如需清理可执行 `git rm --cached <file>`。
- 仓库体积控制目标：克隆后仅包含代码、配置、文档与轻量数据；完整运行需要额外恢复 `Content/`、安装 UE 5.3.2 与外部插件，并执行 `npm install` / 编译工程。

---

## 如何使用

### 1. 环境准备

- **操作系统**：Windows 10/11 64 位
- **引擎**：Unreal Engine **5.3.2**（源码/启动器版均可，工程内 `EngineAssociation` 为 GUID，请按本机安装路径调整）
- **Visual Studio 2022**：安装“使用 C++ 的游戏开发”工作负载与 Windows 10/11 SDK
- **Git**：支持子模块（`git submodule`）
- **Node.js**：建议 18+（构建 Pixel Streaming 前端）
- **Python**：3.10+（AIUEBridge MCP/Web GUI、部分工具脚本）
- **GPU**：建议支持 DX12 / SM6；工程默认已启用 Lumen、Nanite、Virtual Shadow Maps

### 2. 克隆仓库

```bash
git clone --recursive https://github.com/rexfo9354-stack/GeoAgent-For-UnrealEngine.git
cd GeoAgent-For-UnrealEngine
```

如果已克隆但未拉取子模块：

```bash
git submodule update --init --recursive
```

### 3. 恢复 `Content/` 资源

仓库只包含源码与配置。将本地 `Content/` 目录复制回工程根目录，确保至少包含：

- `/Game/GameMap/GameMap`（`Config/DefaultEngine.ini` 中的启动关卡）
- `/Game/GameBase/BP_GameBase`、`BP_GameInstance`、`BP_Pawn`、`BP_GamePlayer` 等示例蓝图
- 场景使用的 Cesium Tileset、材质、POI 标记、植被/建筑等资源

### 4. 生成工程并编译

1. 右键 `gameBase.uproject` → **Generate Visual Studio project files**。
2. 打开 `gameBase.sln`，选择 `Development Editor` / `Win64`，编译 **gameBaseEditor**。
3. 或在命令行执行：

```bat
call "D:\ProgramFiles\Epic Games\UE_5.3\Engine\Build\BatchFiles\Build.bat" ^
  gameBaseEditor Win64 Development ^
  -Project="D:\UrealEngie\gameBaseFatapro\gameBase.uproject" -WaitMutex
```

也可修改 `RebuildEditor.bat` 顶部的 `ENGINE`、`WINSDK_BIN` 为本机路径后执行：

```bat
RebuildEditor.bat /kill
```

该脚本会清理 Live Coding 补丁 DLL、全量重建 `gameBaseEditor` 并重写 `UnrealEditor.modules`，用于解决“modules missing / different engine version”弹窗。

### 5. 启动 UE 编辑器

- 双击 `gameBase.uproject` 打开编辑器，默认启动关卡为 `/Game/GameMap/GameMap`。
- 在 **Edit → Plugins** 中确认所需插件已启用（与 `gameBase.uproject` 中一致）：
  - `CesiumForUnreal`（需自行安装 Cesium for Unreal 2.16.x）
  - `VaRest`、`JsonBlueprintUtilities`、`DTSubsystem`（市场/外部插件）
  - `PixelStreaming`、`PixelStreamingPlayer`、`WebBrowserWidget`
  - `BlueprintWebSocket`、`RoadBuilder`、`PCG`、`USDImporter` 等
- 首次启动若提示插件缺失，请先安装对应插件或暂时禁用未使用插件后重新生成工程。

### 6. 启动 Web 业务大屏（Pixel Streaming）

UE 侧（编辑器 **像素流送 / Pixel Streaming** 菜单或启动参数）：

- Streamer Port：`8889`
- Viewer Port：`80`
- 编码：`H264`（工程已在 `Config/DefaultEngine.ini` 中配置 4K 高码率、低延迟）
- 启动信令服务并选择要流送的关卡/编辑器

Web 侧：

```bat
cd Web\pixelstreaming
npm install
npm run build
python serve_dist.py 5500
```

打开 `http://127.0.0.1:5500/`。也可以使用 `start_panel.bat`（注意其中 Python 路径为本机 Anaconda 绝对路径，请按环境修改）。

独立游戏进程可连接信令：

```text
-PixelStreamingURL=ws://127.0.0.1:8889 -PixelStreamingEncoderCodec=H264
```

Web 页面通过 `emitUIInteraction` 向 UE 发送业务指令：

```js
pixelStreaming.emitUIInteraction({
  actionType: 'VIEW_CONTROL',
  params: { viewType: 'FLY_TO', targetId: 'Building_A', distance: 1200 }
});
```

### 7. 使用编辑器生产工具

- **FoliageBrush**：按 `Shift+3` 打开沉浸式植被绘制 UI，选择多边形/矩形/线段、设置密度与排除项，点击“应用到场景”。
- **Building Facade Studio**：按 `Shift+4` 打开建筑立面生成面板；在关卡中放置并加载 `ACesium3DTileset` 后扫描 Tileset，选择建筑生成壳体。
- **B030 动态网格**：控制台执行 `CBG.B030.Apply`（自动化可加 `quit`）；面板底部按钮支持应用 B030 网格、生成并替换、回滚白膜。
- **POI / UDT 设置**：通过 Window 菜单打开 POI 设置、UDT 设置、路径设置标签页；场景 Actor 添加 `UDT Business Entity` 组件并填写 `EntityId`。

### 8. 使用 AIUEBridge（可选）

1. 在 `Plugins/AIUEBridge/Config/DefaultAIUEBridge.ini` 或 Project Settings → Plugins → AIUEBridge 中确认 HTTP 端口并启动编辑器。
2. 准备 Python 环境：

```bat
cd Plugins\AIUEBridge\mcp_server
python -m venv .venv
.venv\Scripts\activate
pip install -r requirements.txt
copy .env.example .env
```

3. 检查端口一致后启动 Web 控制台或 MCP Server：

```bat
python web_app.py
python server.py
```

- 编辑器请求示例：`curl http://127.0.0.1:8765/api/health`
- **端口提示**：插件内 `DefaultAIUEBridge.ini` 当前为 `MCPPort=18765`，而示例 README / `.env.example` 使用 `8765`；请保证 UE 插件端口与 `.env` 中的 `UE_BRIDGE_URL` 一致。
- `.env` 含本地配置，已被 `.gitignore` 排除，不会提交到仓库。

### 9. 数据转换与脚本

- `Tools/POI86_Hefei_Pipeline/`：POI86/OSM → SHP / GeoJSON / 3D Tiles，详见目录内说明文档。
- `Tools/CBGExtraction/`：从 TIF/矢量提取建筑特征、聚类模板并生成 PCG 目录，见 `README_P1P2.md`。
- `Tools/MagSurvey/`：大蜀山物探数据构建。
- `Scripts/`：在 UE 编辑器 Python 环境中运行的场景布置与验证脚本（如 `place_hefei_gba_tiles.py`、`place_mag_survey_dashushan.py`、`setup_shushan_pcg.py` 等）；部分脚本包含本机绝对路径，使用前请按实际工程路径调整。

---

## 适用版本

| 组件 | 版本 / 兼容性 |
| --- | --- |
| **Unreal Engine** | **5.3.2**（已验证日志 `5.3.2-29314046+++UE5+Release-5.3`）；各插件 `EngineVersion` 标注 `5.3.0`；UE 5.4+ 未验证，升级需自行适配 API |
| **平台** | Windows 64 位（Win64）为主；编辑器工具与 AIUEBridge 仅 Win64 / Editor |
| **渲染** | DX12 / SM6；Lumen、Nanite、Virtual Shadow Maps 已启用 |
| **Visual Studio** | Visual Studio 2022（C++ 游戏开发工作负载 + Windows SDK） |
| **Cesium for Unreal** | **2.16.x**（开发验证版本 **2.16.1**），依赖 `CesiumRuntime`、`SampleHeightMostDetailed`、Metadata/Features API |
| **Pixel Streaming 前端** | `@epicgames-ps/lib-pixelstreamingfrontend-ue5.3` `^1.0.9`，UE 5.3 对应版本 |
| **RoadBuilder** | 仓库内 `Plugins/RoadBuilder-master`，`EngineVersion 5.3.0` |
| **AIUEBridge** | 插件 `VersionName 1.0`，`EngineVersion 5.3.0`；Python 3.10+，Ollama 可选（默认 `qwen2.5:7b`） |
| **CesiumVegetation / FoliageBrush** | `VersionName 0.2.0`，`EngineVersion 5.3.0`；独立仓库子模块，当前固定提交 `2e23c1b` |
| **CesiumBuildingGenerator** | `VersionName 0.2.0`，`EngineVersion 5.3.0`，依赖 `CesiumForUnreal` + `ProceduralMeshComponent` |
| **Node.js** | 建议 18 及以上（webpack 5 / TypeScript 4.9 构建环境） |
| **Python** | 3.10+（AIUEBridge 服务端；工具脚本另需 numpy / shapely / pyproj 等按脚本说明安装） |

---

## 依赖与外部插件

工程本身不包含（或因体积/授权未纳入 Git）但运行需要的依赖：

1. **Cesium for Unreal 2.16.x**：在 Epic Launcher / Fab 安装到 UE 5.3 或工程插件目录。
2. **VaRest、JsonBlueprintUtilities、DTSubsystem**：来自市场/外部工程，需自行安装或从原工程插件目录恢复。
3. **Content/ 资源**：见上文，需本地恢复。
4. **第三方美术资源**：`NorwayMaple`、`PN_GrassLibrary`、`PN_interactiveSpruceForest`、`StarterContent`、`UltraDynamicSky` 等仅存在于本地 `Content/`，仓库不包含；使用请遵守各自授权。
5. **Python 依赖**：AIUEBridge 见 `Plugins/AIUEBridge/mcp_server/requirements.txt`；数据管线脚本依赖见各 `Tools/*/README*`。
6. **Git 子模块**：`Plugins/CesiumVegetation` 指向 `https://github.com/rexfo9354-stack/FoliageBrush.git`。

---

## 已知限制与注意事项

- **仓库不含 `Content/`、`Binaries/`、`Intermediate/`、`Saved/`、`DerivedDataCache/`**：这是为满足 GitHub 单文件 100MB / 仓库体积限制而采用的标准 UE 代码仓库策略。
- **绝对路径**：`RebuildEditor.bat`、`start_panel.bat`、部分 `Scripts/*.py` 中硬编码了开发机路径（`D:\UrealEngie\...`、`D:\ProgramFiles\Epic Games\UE_5.3`、Anaconda Python 等），在其他机器使用前需修改。
- **AIUEBridge 端口**：插件配置为 `18765`，示例文档/`.env.example` 为 `8765`，请统一；`.env` 已被忽略。
- **Hefei Tileset 能力限制**：已确认合肥白膜 Tileset 不含 `EXT_mesh_features` / 属性表，因此无法按 Feature 直接替换单体建筑；工程采用运行时 `UProceduralMeshComponent` 壳体作为回退方案（见 `CesiumBuildingGenerator/README_Phase3.md`）。
- **中文字符串传输**：历史 Pixel Streaming 通道对中文 JSON 键/字符串存在编码问题；业务协议已尽量使用 ASCII 键名和 Hex 编码，新增协议字段请遵循现有约定。
- **子模块改动**：`Plugins/CesiumVegetation` 是独立 Git 仓库；如需提交该插件修改，请在其仓库内提交并推送，再更新主仓库子模块指针。
- **未验证版本**：UE 5.4/5.5/5.6、Cesium 2.17+ 未作为发布目标验证，相关 API（如 `SampleHeightMostDetailed`、Georeference、Tileset 物理网格）可能变化。

---

## 相关文档

| 文档 | 内容 |
| --- | --- |
| `SESSION_FEATURE_IMPLEMENTATION.md` | UDT 通信架构、相机飞行、测量工具、实体注册等会话级功能实现记录 |
| `POI_Selection_Changelog_2026-09-01.md` | POI 分类筛选、点击选中高亮、轮廓修复、双击俯视飞行 |
| `POI_MarkerFilter_ApplyGuide.md` | POI 标记筛选配置说明 |
| `FINAL_INSTRUCTIONS.txt` / `B030_ConsoleScript.txt` | B030 动态建筑网格面板与控制台使用说明 |
| `Plugins/AIUEBridge/README.md` | AIUEBridge 架构、安装、配置、28 个工具与 HTTP API |
| `Plugins/AIUEBridge/mcp_server/README.md` | Python MCP Server / Web GUI / Ollama CLI 使用说明 |
| `Plugins/CesiumBuildingGenerator/README_Phase1.md` / `README_Phase2.md` / `README_Phase3.md` | 建筑立面生成器各阶段设计与验证 |
| `Plugins/CesiumVegetation/README.md` | FoliageBrush 使用说明（子模块内） |
| `Web/pixelstreaming/README.md` | Pixel Streaming 前端启动与 Web ↔ UE 业务通信协议 |
| `Tools/POI86_Hefei_Pipeline/`、`Tools/CBGExtraction/README_P1P2.md` | GIS/POI/建筑特征数据管线说明 |
