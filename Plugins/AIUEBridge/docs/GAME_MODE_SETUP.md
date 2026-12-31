# 一键创建并配置 GameMode（BP_GameMode2）

本文说明如何用 **mcp_server + AIUEBridge 插件** 创建 `BP_GameMode2` / `BP_Pawn` / `BP_PlayerController`，并自动写入 GameMode 蓝图 **Classes** 面板中的默认类（与编辑器截图一致）。

---

## 能做什么 / 不能做什么

| 能力 | 状态 |
|------|------|
| 创建 `BP_GameMode2`（父类 `GameModeBase`） | ✅ |
| 创建 `BP_Pawn`、`BP_PlayerController` | ✅ |
| 设置 GameMode **Classes**：Default Pawn、Player Controller、Replay Spectator PC 等 | ✅ `configure_game_mode` |
| 写入 **项目设置 → Maps & Modes** 的默认 GameMode | ✅ `set_project_default_game_mode` |
| 设置蓝图 Class Defaults（IMC / Input Action 引用等） | ✅ `set_blueprint_defaults` |
| 删除 IMC 按键绑定（如 LookAction←Mouse2D） | ✅ `remove_input_mapping` |
| 关卡 World Settings GameMode Override | ❌ Phase B 尚未支持 |
| 蓝图 Event Graph 复杂节点连线 | ❌ 尚未支持 |

---

## 前置条件

1. UE 编辑器已打开目标工程，**AIUEBridge 插件已编译并加载**
2. 插件 HTTP 服务运行中（默认 `http://127.0.0.1:8765`）
3. 若刚拉取含 `configure_game_mode` / Phase A 新 Tool 的 C++ 改动：**重新编译插件并重启编辑器**
4. `mcp_server` 依赖已安装，`.env` 中 `UE_BRIDGE_URL` 与插件 `MCPPort` 一致

自检：

```bash
curl http://127.0.0.1:8765/api/health
curl http://127.0.0.1:8765/api/tools
# 列表中应包含 configure_game_mode、set_project_default_game_mode、set_blueprint_defaults、remove_input_mapping
```

---

## Phase A：项目默认 GM + BP_Pawn Input + 修正 Look 映射

资产已存在时（如 CPPtest），推荐：

```bash
cd mcp_server
python scripts/create_assets.py --camera-config --path /Game
```

等价于依次调用：

1. `set_project_default_game_mode` → `GlobalDefaultGameMode = BP_GameMode2`
2. `set_blueprint_defaults` → `BP_Pawn` 的 `DefaultMappingContext` / `DragAction` / `LookAction` 等
3. `remove_input_mapping` → 删除 `LookAction` ← `Mouse2D`

PowerShell 单步示例：

```powershell
# 1) 项目默认 GameMode
$body = @{
  tool = "set_project_default_game_mode"
  params = @{ game_mode_path = "/Game/BP_GameMode2"; game_default_map = "/Game/NewMap3" }
} | ConvertTo-Json -Depth 5
Invoke-RestMethod -Uri "http://127.0.0.1:8765/api/tool/execute" -Method POST -Body $body -ContentType "application/json"

# 2) BP_Pawn Class Defaults
$body = @{
  tool = "set_blueprint_defaults"
  params = @{
    asset_path = "/Game/BP_Pawn"
    properties = @(
      @{ name = "DefaultMappingContext"; value = "/Game/IMC_Default" }
      @{ name = "DragAction"; value = "/Game/DragAction" }
      @{ name = "LookAction"; value = "/Game/LookAction" }
    )
  }
} | ConvertTo-Json -Depth 6
Invoke-RestMethod -Uri "http://127.0.0.1:8765/api/tool/execute" -Method POST -Body $body -ContentType "application/json"

# 3) 移除 Look←Mouse2D
$body = @{
  tool = "remove_input_mapping"
  params = @{
    mapping_context_path = "/Game/IMC_Default"
    action_path = "/Game/LookAction"
    key = "Mouse2D"
  }
} | ConvertTo-Json -Depth 5
Invoke-RestMethod -Uri "http://127.0.0.1:8765/api/tool/execute" -Method POST -Body $body -ContentType "application/json"
```

---

## 方式一：一键脚本（推荐）

在 `mcp_server` 目录执行：

```bash
cd mcp_server
python scripts/create_assets.py --game-framework
```

指定内容路径：

```bash
python scripts/create_assets.py --game-framework --path /Game
```

### 脚本会做什么

1. 创建（若不存在则跳过创建错误并继续）：
   - `/Game/BP_Pawn` ← `Pawn`
   - `/Game/BP_PlayerController` ← `PlayerController`
   - `/Game/BP_GameMode2` ← `GameModeBase`
2. 调用 `configure_game_mode`，写入：
   - **Default Pawn Class** → `BP_Pawn`
   - **Player Controller Class** → `BP_PlayerController`
   - **Replay Spectator Player Controller Class** → `BP_PlayerController`

对应 Python 入口：`asset_factory.setup_game_mode_framework()`。

---

## 方式二：仅配置已有 GameMode

蓝图已存在时，只改 Classes 面板：

```bash
curl -X POST http://127.0.0.1:8765/api/tool/execute ^
  -H "Content-Type: application/json" ^
  -d "{\"tool\":\"configure_game_mode\",\"params\":{\"asset_path\":\"/Game/BP_GameMode2\",\"default_pawn_class\":\"/Game/BP_Pawn\",\"player_controller_class\":\"/Game/BP_PlayerController\",\"replay_spectator_player_controller_class\":\"/Game/BP_PlayerController\"}}"
```

PowerShell 示例：

```powershell
$body = @{
  tool = "configure_game_mode"
  params = @{
    asset_path = "/Game/BP_GameMode2"
    default_pawn_class = "/Game/BP_Pawn"
    player_controller_class = "/Game/BP_PlayerController"
    replay_spectator_player_controller_class = "/Game/BP_PlayerController"
  }
} | ConvertTo-Json -Depth 5

Invoke-RestMethod -Uri "http://127.0.0.1:8765/api/tool/execute" -Method POST -Body $body -ContentType "application/json"
```

---

## 方式三：配方 JSON / 示例全套

完整示例（蓝图 + GameMode 配置 + Enhanced Input）：

```bash
python scripts/create_assets.py --sample
# 或
python scripts/create_assets.py --recipe sample_project_assets.json
```

配方文件：`mcp_server/recipes/sample_project_assets.json`（内含 `configure_game_mode` 步骤）。

---

## 方式四：Web GUI / Agent / MCP

确保 UE 与 mcp_server Web 均已启动后，可对 Agent 说：

> 创建 BP_GameMode2、BP_Pawn、BP_PlayerController，并把 GameMode 的 Default Pawn 和 Player Controller 指到这两个蓝图。

Agent 应调用：

1. `create_blueprint` × 3  
2. `configure_game_mode`  

也可在 Cursor 通过 MCP 直接调用同名 Tool（schema 见 `mcp_server/tools_schema.py`）。

---

## Tool：`configure_game_mode`

### 参数

| 参数 | 必填 | 说明 |
|------|------|------|
| `asset_path` | ✅ | GameMode 蓝图路径，如 `/Game/BP_GameMode2` |
| `default_pawn_class` | | 默认 Pawn，如 `/Game/BP_Pawn` |
| `player_controller_class` | | 玩家控制器，如 `/Game/BP_PlayerController` |
| `replay_spectator_player_controller_class` | | 回放旁观者控制器 |
| `game_state_class` | | 游戏状态类 |
| `player_state_class` | | 玩家状态类 |
| `hud_class` | | HUD 类 |
| `spectator_class` | | 旁观者类 |
| `game_session_class` | | 游戏会话类 |
| `server_stat_replicator_class` | | 服务端统计复制类 |

类参数可为：

- 蓝图包路径：`/Game/BP_Pawn`
- 原生类短名：`Pawn`、`PlayerController`、`GameStateBase` 等
- 生成类路径：`/Game/BP_Pawn.BP_Pawn_C`

### 与编辑器 Classes 面板对应关系

| 编辑器（中文） | 参数名 | 属性 |
|----------------|--------|------|
| 游戏会话类 | `game_session_class` | `GameSessionClass` |
| 游戏状态类 | `game_state_class` | `GameStateClass` |
| 玩家控制器类 | `player_controller_class` | `PlayerControllerClass` |
| 玩家状态类 | `player_state_class` | `PlayerStateClass` |
| HUD 类 | `hud_class` | `HUDClass` |
| 默认 Pawn 类 | `default_pawn_class` | `DefaultPawnClass` |
| 旁观者类 | `spectator_class` | `SpectatorClass` |
| 重新播放旁观者玩家控制器类 | `replay_spectator_player_controller_class` | `ReplaySpectatorPlayerControllerClass` |
| 服务端统计数据复制类 | `server_stat_replicator_class` | `ServerStatReplicatorClass` |

### 实现位置

| 层 | 文件 |
|----|------|
| UE 插件 | `Plugins/AIUEBridge/.../AIBlueprintTools.cpp` → `ConfigureGameMode` |
| 注册 | `AIToolRegistry.cpp` → `configure_game_mode` |
| MCP / Agent schema | `mcp_server/tools_schema.py` |
| Python 封装 | `mcp_server/asset_factory.py` → `configure_game_mode` / `setup_game_mode_framework` |
| CLI | `mcp_server/scripts/create_assets.py --game-framework` |

---

## 验证结果

1. 打开 Content Browser，确认三个蓝图存在  
2. 打开 `BP_GameMode2` → **类默认值 / Classes**  
3. 确认 **默认 Pawn 类**、**玩家控制器类** 等已指向对应蓝图  
4. 打开 **项目设置 → 地图和模式**，确认默认 GameMode 为 `BP_GameMode2`（或已用 `set_project_default_game_mode`）  
5. 打开 `BP_Pawn` Class Defaults → Input，确认 IMC / Actions 已赋值  
6. 打开 `IMC_Default`，确认已无 `LookAction ← Mouse2D`（若执行了 `--camera-config`）

---

## Tool：`set_project_default_game_mode`

| 参数 | 必填 | 说明 |
|------|------|------|
| `game_mode_path` | ✅ | 如 `/Game/BP_GameMode2` |
| `game_default_map` | | 可选，如 `/Game/NewMap3` |

## Tool：`set_blueprint_defaults`

| 参数 | 必填 | 说明 |
|------|------|------|
| `asset_path` | ✅ | 蓝图路径 |
| `properties` | ✅ | `[{ "name": "DragAction", "value": "/Game/DragAction" }, ...]` |

`name` 必须是 C++ `UPROPERTY` 名。支持 Object / SoftObject / SoftClass / Class / float / int / bool / string / name。

## Tool：`remove_input_mapping`

| 参数 | 必填 | 说明 |
|------|------|------|
| `mapping_context_path` | ✅ | 如 `/Game/IMC_Default` |
| `action_path` | ✅ | 如 `/Game/LookAction` |
| `key` | | 可选；省略则删除该 Action 全部按键 |

---

## 故障排查

| 现象 | 处理 |
|------|------|
| `Unknown tool: configure_game_mode` / `set_blueprint_defaults` | 插件未含新代码或未热载：重新编译插件并重启 UE |
| `asset_path must be a GameMode` | 目标蓝图父类不是 `GameModeBase` / `GameMode` |
| `Cannot resolve class: /Game/BP_Pawn` | 先创建 Pawn 蓝图，或检查路径是否正确 |
| `Property not found on CDO` | 属性名须与 C++ UPROPERTY 一致；父类未声明该属性则失败（见返回 `errors`） |
| 创建失败但资产已存在 | `--game-framework` 会跳过创建错误并继续配置；确认最终 `configure_game_mode` 为成功 |
| 配置后编辑器未显示 | 关闭再打开蓝图；确认资产已保存（工具会尝试保存包） |
| 连不上 `:8765` | Project Settings → Plugins → AIUEBridge → Auto Start Server / MCPPort |

---

## 相关文档

- mcp_server 总览与 Tool 列表：[`mcp_server/README.md`](../mcp_server/README.md)
- Cursor 蓝图 → C++：[`docs/CURSOR_CPP_CODEGEN.md`](./CURSOR_CPP_CODEGEN.md)
