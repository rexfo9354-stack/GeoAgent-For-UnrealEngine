# Phase A Tools — 开发说明

本批新增 3 个 Tool，用于补齐「项目默认 GameMode / 蓝图 Class Defaults / 删除 IMC 映射」。

## 新增 Tool

| Tool | 实现 | 说明 |
|------|------|------|
| `set_project_default_game_mode` | `AIBlueprintTools::SetProjectDefaultGameMode` | 写 `UGameMapsSettings::GlobalDefaultGameMode` |
| `set_blueprint_defaults` | `AIBlueprintTools::SetBlueprintDefaults` | 写蓝图 CDO 属性（含 Object 引用） |
| `remove_input_mapping` | `AIGameplayTools::RemoveInputMapping` | `UnmapKey` / `UnmapAllKeysFromAction` |

## 编译与验证

1. 关闭目标游戏工程编辑器中可能占用的 Live Coding
2. 用 **含 AIUEBridge 插件的工程**（或 AIUEBridgeTest）编译插件
3. 重启 UE，确认：

```bash
curl http://127.0.0.1:8765/api/tools
```

应看到上述 3 个新 Tool（总计 28）。

4. 对 CPPtest 执行：

```bash
cd mcp_server
python scripts/create_assets.py --camera-config --path /Game
```

## 未包含（Phase B）

- `set_level_game_mode`（关卡 World Settings Override）
