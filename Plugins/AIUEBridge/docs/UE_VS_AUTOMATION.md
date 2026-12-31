# UE 编辑器 × Visual Studio 自动化代码开发指南

> 适用版本：UE 5.3 / AIUEBridge `Source/AIUEBridge/`（35 tools，端口 18765）
> 目标：打通「AI 写代码 → VS 编译 → UE 热重载 → 资产验证」的闭环

---

## 目录

- [一、整体链路](#一整体链路)
- [二、环境准备](#二环境准备)
- [三、三种编译方式](#三三种编译方式)
- [四、Visual Studio 工程配置](#四visual-studio-工程配置)
- [五、AIUEBridge 驱动的自动化开发闭环](#五aiuebridge-驱动的自动化开发闭环)
- [六、蓝图与 C++ 的对接策略](#六蓝图与-c-的对接策略)
- [七、命令行与脚本化编译](#七命令行与脚本化编译)
- [八、常见问题](#八常见问题)
- [九、速查表](#九速查表)

---

## 一、整体链路

```
┌─────────────────┐   ① MCP tool_calls    ┌──────────────────┐
│  Cursor / AI    │ ────────────────────► │  AIUEBridge 插件  │
│  (自然语言/规划) │ ◄──────────────────── │  (UE 内执行)      │
└─────────────────┘   ② JSON 结果         └──────────────────┘
        │                                        │
        │ ③ 生成 C++ 代码                        │ ④ 直接改蓝图
        ▼                                        ▼
┌─────────────────┐                    ┌──────────────────┐
│ Visual Studio   │ ⑤ F5 编译/Live Coding │  UE 编辑器        │
│ (Source/*.cpp)  │ ──────────────────► │  (资产实时验证)   │
└─────────────────┘                    └──────────────────┘
        ▲                                        │
        │ ⑥ 编译报错 → AI 读 Output Log 修正     │
        └────────────────────────────────────────┘
```

**两条并行的自动化路径：**

| 路径 | 适用 | 载体 |
|------|------|------|
| **A. AI 直接操作蓝图** | 逻辑原型、资产搭建、参数配置 | `add_graph_node` / `connect_pins` / `create_blueprint` / `set_blueprint_defaults` |
| **B. AI 生成 C++ → VS 编译** | 正式实现、性能敏感逻辑、引擎级封装 | `export_for_cursor` → `Source/*.h/.cpp` → VS 编译 |

> 路径 A 无需编译，秒级生效；路径 B 需走 VS/UBT 编译链。

---

## 二、环境准备

### 2.1 必需组件

| 组件 | 版本 | 校验 |
|------|------|------|
| Visual Studio | 2022，含「使用 C++ 的游戏开发」工作负载 | `vs_BuildTools.exe --version` |
| Unreal Engine | 5.3+ | 编辑器 `Help → About` |
| Python | 3.10+ | `python --version`（本机需先安装） |

VS 2022 需勾选的**单个组件**：
- `MSVC v143 x64/x86 build tools`
- `Windows 10/11 SDK`
- `C++ CMake tools for Windows`（可选）

### 2.2 生成 VS 工程

```
右键 AIUEBridgeTest.uproject → Generate Visual Studio project files
```

或命令行：

```powershell
& "C:\Program Files\Epic Games\UE_5.3\Engine\Build\BatchFiles\Build.bat" `
  -projectfiles `
  "D:\UrealEngie\gameBaseFatapro\Plugins\AIUEBridge\AIUEBridgeTest.uproject"
```

生成的 `AIUEBridgeTest.sln` 中会同时包含：

| 工程 | 角色 |
|------|------|
| `AIUEBridge` | **插件模块**（本次开发的主体） |
| `AIUEBridgeTest` | 测试游戏模块（可忽略） |
| `UE5` | 引擎模块（只读，用于跳转到引擎源码） |

### 2.3 插件自动启动验证

编辑器启动后，Output Log 中应出现：

```
LogAIUEBridge: AIUEBridge MCP server started on port 18765
LogAIUEBridge: AIUEBridge execution layer initialized (UE 5.3+)
```

命令行自检：

```powershell
curl.exe http://127.0.0.1:18765/api/health
curl.exe http://127.0.0.1:18765/api/tools   # 期望 count = 35
```

---

## 三、三种编译方式

### 3.1 全量编译（改动 Build.cs / 新增 UCLASS 时必须）

```powershell
& "C:\Program Files\Epic Games\UE_5.3\Engine\Build\BatchFiles\Build.bat" `
  AIUEBridgeEditor Win64 Development `
  -project="D:\UrealEngie\gameBaseFatapro\Plugins\AIUEBridge\AIUEBridgeTest.uproject" `
  -waitmutex
```

或直接右键 `.uproject` → `Generate Visual Studio project files` 后在 VS 里 `生成 → 生成解决方案`。

**触发全量的场景**：
- 修改 `AIUEBridge.Build.cs`（增删依赖模块）
- 新增/删除 `UCLASS` / `USTRUCT` / `UPROPERTY`（改变反射布局）
- 新增 `.generated.h` 参与的类

### 3.2 Live Coding（仅改 `.cpp` 实现，编辑器不重启）

**最快路径**，2–20 秒生效：

| 步骤 | 操作 |
|------|------|
| 1 | UE 编辑器 `Tools → Live Coding`（或 `Ctrl+Alt+11`） |
| 2 | VS 中编译改动的 `.cpp`（`Ctrl+Shift+B` 或 `生成 → 仅生成项目`） |
| 3 | VS 底部输出出现 `Live coding patch is now enabled` |

**限制**（本项目相关）：

| 限制 | 影响 | 规避 |
|------|------|------|
| 不能新增/删除 UCLASS | 新增 `UPROPERTY` 失败 | 走全量编译 |
| 不能改 `Build.cs` | 依赖缺失报错 | 走全量编译 |
| 插件模块重载受限 | 部分 `IMPLEMENT_MODULE` 改动不生效 | 关闭编辑器，全量编译 |
| 新增 `FHttpRouter` 路由需重启 | `StartupModule` 逻辑不重跑 | 改完重启编辑器 |

> **本项目建议**：`FAIToolRegistry::RegisterAllTools()` 在 `StartupModule` 中调用。**新增工具后必须重启编辑器**（或全量编译后重启），Live Coding 不会重新注册工具。

### 3.3 编译产物位置

```
D:\UrealEngie\gameBaseFatapro\Plugins\AIUEBridge\
├── Binaries\Win64\
│   ├── Uncooked\Windows\AIUEBridge.dll        ← 插件模块
│   └── AIUEBridgeEditor.modules               ← 模块清单
├── Intermediate\Build\Win64\                 ← 中间产物
└── Plugins\AIUEBridge\Binaries\              ← ⚠ 旧版残留，勿用
```

> **注意**：本工程内 `Plugins/AIUEBridge/` 是**旧版插件副本**（28 tools，`.uplugin` 已被改名为 `.uplugin.disabled`）。编译产物应落在根 `Binaries\`，确认 VS 的输出路径不是 `Plugins\AIUEBridge\Binaries\`。

---

## 四、Visual Studio 工程配置

### 4.1 关键设置

| 项 | 值 | 位置 |
|----|----|----|
| 平台 | `x64` | 工具栏 |
| 配置 | `Development Editor` | 工具栏 |
| 启动项目 | `AIUEBridgeTest.uproject` | 解决方案属性 |
| 调试器 | 混合（Managed + Native） | 项目属性 → 调试 |

### 4.2 IntelliSense 失效的常见原因

UE 项目的 `.h` 依赖 UHT 生成的 `.generated.h`，若 VS 卡顿或红线：

1. 确认 `Binaries\Win64\` 与 `Intermediate\Build\Win64\UnrealEditor\Inc\` 存在
2. VS → `项目 → 重新生成`（不重建 UE 工程）
3. 检查 `.vsconfig` 中是否缺少组件：

```json
{
  "components": [
    "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
    "Microsoft.VisualStudio.Component.VC.CMake.Project",
    "Microsoft.VisualStudio.Component.VC.Redist.14.Latest"
  ]
}
```

### 4.3 直接跳到引擎源码

在 VS 中右键任意 `UBlueprint` / `UEdGraph` 等引擎类型 → `转到定义`，即可定位到引擎源码，提升编写 `add_graph_node` / `connect_pins` 这类底层 API 的效率。

---

## 五、AIUEBridge 驱动的自动化开发闭环

### 5.1 完整闭环（推荐流程）

```
① AI 读现状     scan_blueprint_assets / read_blueprint
                          ↓
② 导出契约      export_for_cursor → Saved/AIUEBridge/cursor_blueprint_context.md
                          ↓
③ AI 写 C++     Cursor @cursor_blueprint_context.md → Source/<Module>/*.h/.cpp
                          ↓
④ VS 编译       Ctrl+Shift+B（全量改 Build.cs / Live Coding 改 .cpp）
                          ↓
⑤ UE 验证       重启编辑器 / Live Coding 生效 → 打开蓝图确认
                          ↓
⑥ 资产对接      蓝图 Reparent 到新 C++ 类 / set_blueprint_defaults 注入参数
                          ↓
⑦ 回归         compile_blueprint + read_blueprint 校验
```

### 5.2 第 ② 步：导出蓝图契约

```powershell
$body = @{
  tool   = "export_for_cursor"
  params = @{ path = "/Game"; format = "both"; write_to_file = $true }
} | ConvertTo-Json -Depth 5

Invoke-RestMethod -Uri "http://127.0.0.1:18765/api/tool/execute" `
  -Method Post -ContentType "application/json" -Body $body
```

产出：

| 文件 | 用途 |
|------|------|
| `Saved/AIUEBridge/cursor_blueprint_context.md` | Cursor `@` 引用，生成 C++ 的提示源 |
| `Saved/AIUEBridge/cursor_blueprint_context.json` | 结构化 schema，程序化消费 |

### 5.3 第 ③ 步：AI 写 C++ 的约束规则

`.cursor/rules/aiuebridge-cpp-codegen.mdc` 已固化以下规则，VS 内同样适用：

| 规则 | 说明 |
|------|------|
| 先同步蓝图上下文 | 禁止凭记忆写变量名 |
| 蓝图契约为准 | 变量名 / 函数名 / 已实现 Interface 不得臆造 |
| 使用建议宏 | `UPROPERTY` / `UFUNCTION(BlueprintCallable)` / `UINTERFACE` |
| 禁止编造路径 | 路径必须来自 `scan_blueprint_assets` / `read_blueprint` |

### 5.4 第 ④ 步：让 AI 触发编译

AI 具备 Shell 能力时（Web GUI `ENABLE_SHELL=true`）可直接调用：

```powershell
& "C:\Program Files\Epic Games\UE_5.3\Engine\Build\BatchFiles\Build.bat" `
  AIUEBridgeEditor Win64 Development `
  -project="D:\UrealEngie\gameBaseFatapro\Plugins\AIUEBridge\AIUEBridgeTest.uproject" `
  -waitmutex
```

编译输出再交由 AI 分析，定位到具体文件行号并自动修改，形成 `编译 → 报错 → 修复` 循环。

### 5.5 第 ⑤ 步：编辑器内实时验证

| 验证方式 | 工具 | 用途 |
|----------|------|------|
| 结构校验 | `read_blueprint` | 确认新 C++ 成员已出现在蓝图变量列表 |
| 编译校验 | `compile_blueprint` | 确认蓝图无编译错误 |
| 逻辑校验 | `add_graph_node` + `connect_pins` | 在真实图上连出调用链 |
| 快照备份 | `backup_blueprint_graph` | 大改前先备份 |

### 5.6 闭环示例：给 Pawn 加一个相机组件并接入输入

```powershell
$ue = "http://127.0.0.1:18765/api/tool/execute"

function Invoke-UE($tool, $params) {
  $b = @{ tool = $tool; params = $params } | ConvertTo-Json -Depth 6
  Invoke-RestMethod -Uri $ue -Method Post -ContentType "application/json" -Body $b
}

# 1) 备份
Invoke-UE "backup_blueprint_graph" @{ asset_path = "/Game/BP_Pawn" }

# 2) 读现状
Invoke-UE "read_blueprint" @{ asset_path = "/Game/BP_Pawn" }

# 3) 加相机组件
Invoke-UE "add_component" @{
  asset_path      = "/Game/BP_Pawn"
  component_class = "UCameraComponent"
  component_name  = "Camera"
}

# 4) 编译校验
Invoke-UE "compile_blueprint" @{ asset_path = "/Game/BP_Pawn" }
```

---

## 六、蓝图与 C++ 的对接策略

### 6.1 两种归属方向

| 方向 | 做法 | 适用 |
|------|------|------|
| **蓝图实现 → C++ 声明** | 蓝图定义变量/函数，`export_for_cursor` 导出后 AI 写 C++ 实现类 | 接口先行、逻辑后补 |
| **C++ 实现 → 蓝图引用** | 先写 C++ 类，编译后蓝图 Reparent 或 `set_blueprint_defaults` 注入 | 性能敏感、需复用 |

### 6.2 用 `set_blueprint_defaults` 注入 C++ 类默认值

```powershell
Invoke-UE "set_blueprint_defaults" @{
  asset_path = "/Game/BP_Pawn"
  properties = @{
    DefaultMappingContext = @{ object_path = "/Game/Input/IMC_Default" }
    CameraComponent       = @{ object_path = "/Game/BP_Pawn.CameraComponent" }
  }
}
```

> 注入 `CameraComponent` 这类 SCS 组件引用前，需确认该组件已由 `add_component` 创建并编译。

### 6.3 关卡蓝图的 C++ 对接

`add_graph_node` / `connect_pins` 通过 `ResolveBlueprintOrLevelScript` 同时支持关卡蓝图：

```powershell
Invoke-UE "add_graph_node" @{
  asset_path = "/Game/Maps/NewMap"
  node_type  = "custom_event"
  event_name = "OnPlayerSpawned"
  graph      = "EventGraph"
}
```

---

## 七、命令行与脚本化编译

### 7.1 UBT 直接编译

```powershell
$env:UE_ROOT = "C:\Program Files\Epic Games\UE_5.3"

& "$env:UE_ROOT\Engine\Build\BatchFiles\Build.bat" `
  AIUEBridgeEditor Win64 Development `
  -project="$PWD\AIUEBridgeTest.uproject" `
  -waitmutex -verbose
```

### 7.2 只编译插件模块

```powershell
& "$env:UE_ROOT\Engine\Build\BatchFiles\Build.bat" `
  AIUEBridgeEditor Win64 Development `
  -Module=AIUEBridge `
  -project="$PWD\AIUEBridgeTest.uproject" `
  -waitmutex
```

### 7.3 Live Coding 命令行

```powershell
# 触发 Live++ 编译（需 VS 已连接 Live Coding 管道）
& "$env:UE_ROOT\Engine\Binaries\ThirdParty\LiveCoding\Console\LiveCodingConsole.exe" `
  -TargetPlatform=Win64 -BuildConfiguration=Development `
  -LiveCodingModules="D:\UrealEngie\gameBaseFatapro\Plugins\AIUEBridge\Binaries\Win64\Uncooked\Windows\AIUEBridge.dll"
```

### 7.4 一键「编译 + 重启编辑器 + 健康检查」

```powershell
$root = "D:\UrealEngie\gameBaseFatapro\Plugins\AIUEBridge"
$ue   = "C:\Program Files\Epic Games\UE_5.3"

# 1) 停编辑器
Get-Process UnrealEditor -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Seconds 2

# 2) 编译
& "$ue\Engine\Build\BatchFiles\Build.bat" AIUEBridgeEditor Win64 Development `
  -project="$root\AIUEBridgeTest.uproject" -waitmutex
if ($LASTEXITCODE -ne 0) { throw "编译失败" }

# 3) 启动
Start-Process "$ue\Engine\Binaries\Win64\UnrealEditor.exe" "$root\AIUEBridgeTest.uproject"

# 4) 等待服务就绪
for ($i = 0; $i -lt 60; $i++) {
  Start-Sleep -Seconds 2
  try {
    $h = Invoke-RestMethod "http://127.0.0.1:18765/api/health" -TimeoutSec 2
    if ($h.status -eq "ok") {
      $t = Invoke-RestMethod "http://127.0.0.1:18765/api/tools"
      "✅ 插件就绪，工具数 = $($t.count)"
      break
    }
  } catch { }
}
```

---

## 八、常见问题

| 现象 | 原因 | 处理 |
|------|------|------|
| 编译报 `Live coding failed: Module has changed` | 改了 Build.cs 或 UCLASS | 停 Live Coding，走全量编译 |
| 编译成功但 `GET /api/tools` 数量没变 | 工具注册在 `StartupModule` | **重启编辑器** |
| 新工具调用返回 `Unknown tool` | 同上，注册未执行 | 重启编辑器 |
| 端口连不上 | UE 用 8765 / Python 用 18765 | 统一 `Config/DefaultAIUEBridge.ini` 与 `mcp_server/.env` |
| VS 编译产物落到 `Plugins\AIUEBridge\Binaries` | 嵌套旧副本干扰 | 删掉 `Plugins\AIUEBridge\`（已 `.uplugin.disabled`） |
| Live Coding 生效但行为未变 | 缓存了旧反射数据 | 全量编译 + 重启 |
| `connect_pins` 报 `from_node not found` | 节点标题不匹配 / 同名 | 先 `read_blueprint` 查准确标题，用 `from_node_index` 消歧 |
| 蓝图连线后编译失败 | 类型不兼容 | `connect_pins` 已做 `CanCreateConnection` 校验；检查手改引脚 |
| Python `python` 命令是占位符 | 未装 Python / 未加 PATH | 安装 Python 3.10+ 并勾选 Add to PATH |
| `.env` 改了不生效 | 配置已加载进内存 | `POST /api/reload` 或重启 `web_app.py` |

---

## 九、速查表

### 端口与地址

| 组件 | 地址 |
|------|------|
| UE 插件 HTTP | `http://127.0.0.1:18765` |
| Web GUI | `http://127.0.0.1:8080` |
| Ollama | `http://127.0.0.1:11434` |
| MCP Server | stdio（由 Cursor 拉起） |

### 常用调用

```powershell
# 工具清单
curl.exe http://127.0.0.1:18765/api/tools

# 执行工具
curl.exe -X POST http://127.0.0.1:18765/api/tool/execute `
  -H "Content-Type: application/json" `
  -d '{"tool":"read_blueprint","params":{"asset_path":"/Game/BP_Pawn"}}'
```

### 关键路径

| 路径 | 内容 |
|------|------|
| `Source/AIUEBridge/` | **插件源码（唯一有效）** |
| `Source/AIUEBridgeTest/` | 测试游戏模块 |
| `Config/DefaultAIUEBridge.ini` | 端口 / 自动启动 |
| `mcp_server/.env` | Python 侧配置 |
| `Saved/AIUEBridge/` | 导出上下文 / 备份 |
| `Plugins/AIUEBridge/` | ⚠ 旧版残留，勿改 |

### 开发该插件时最常用的 5 个工具

| 工具 | 用途 |
|------|------|
| `read_blueprint` | 读蓝图现状，改动前必做 |
| `backup_blueprint_graph` | 改动前备份 |
| `add_graph_node` / `connect_pins` | 在真实图上验证逻辑 |
| `compile_blueprint` | 编译校验 |
| `export_for_cursor` | 生成 AI 上下文，让 AI 写 C++ |
