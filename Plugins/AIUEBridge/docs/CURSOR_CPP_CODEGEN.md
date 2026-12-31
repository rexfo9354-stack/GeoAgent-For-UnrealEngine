# Cursor + AIUEBridge：蓝图梳理 → C++ 代码生成

本文档说明如何用 AIUEBridge 将 UE 编辑器中的蓝图/接口/映射等资产，转换为 Cursor 可理解的上下文，并驱动 C++ 代码编写。

---

## 整体流程

```
UE 编辑器（蓝图/接口/Input 资产）
        ↓  scan / read / export_for_cursor
AIUEBridge 插件（结构化 JSON + Markdown）
        ↓  Saved/AIUEBridge/cursor_blueprint_context.md
Cursor（读取上下文 + MCP Tool）
        ↓
C++ 源码（Source/ 目录）
        ↓  UE 编译
原生类 ↔ 蓝图协作
```

---

## 新增 Tool（BlueprintSchemaTools，5 个）

本项目共 **28 个 Tool**，其中以下 5 个专用于蓝图梳理与 Cursor C++ 生成：

| Tool | 功能 |
|------|------|
| `scan_blueprint_assets` | 梳理 Blueprint、Interface、Widget、Enum、Struct、InputAction、InputMapping、DataTable |
| `read_blueprint_interface` | 读取 BPI 函数列表 + C++ `UINTERFACE` 骨架 |
| `create_blueprint_interface` | 创建 Blueprint Interface 资产 |
| `add_interface_function` | 向 BPI 添加函数 |
| `export_for_cursor` | 导出 Cursor 可读 Markdown/JSON（含 UCLASS/UPROPERTY/UFUNCTION 提示） |

`read_blueprint` 已增强：返回 `implemented_interfaces`、`kind`、`cpp_class_skeleton`。

---

## 步骤 1：梳理项目蓝图资产

### MCP / HTTP 调用

```json
POST /api/tool/execute
{
  "tool": "scan_blueprint_assets",
  "params": {
    "path": "/Game",
    "recursive": true,
    "include_details": true
  }
}
```

### 返回分类

```json
{
  "blueprints": [...],
  "interfaces": [...],
  "widget_blueprints": [...],
  "enums": [...],
  "structs": [...],
  "input_actions": [...],
  "input_mappings": [...],
  "data_tables": [...]
}
```

---

## 步骤 2：创建 Blueprint Interface

```json
{
  "tool": "create_blueprint_interface",
  "params": { "name": "BPI_Interactable", "path": "/Game/Interfaces" }
}
```

```json
{
  "tool": "add_interface_function",
  "params": {
    "asset_path": "/Game/Interfaces/BPI_Interactable",
    "function_name": "Interact"
  }
}
```

---

## 步骤 3：导出 Cursor 上下文（核心）

```json
{
  "tool": "export_for_cursor",
  "params": {
    "path": "/Game",
    "format": "both",
    "write_to_file": true,
    "max_assets": 50
  }
}
```

### 输出文件

| 文件 | 说明 |
|------|------|
| `Saved/AIUEBridge/cursor_blueprint_context.md` | Cursor 可直接 `@` 引用的 Markdown |
| `Saved/AIUEBridge/cursor_blueprint_context.json` | 机器可读完整 schema |

### Markdown 内容示例

```markdown
### BP_Player
- **Path**: `/Game/Characters/BP_Player`
- **Parent**: `Character`

**Suggested C++ class skeleton:**
```cpp
UCLASS(BlueprintType)
class ABP_Player : public ACharacter
{
    GENERATED_BODY()
};
```

| Variable | C++ Type | UPROPERTY hint |
| Health | float | `UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Default")` |

### BPI_Interactable
**Suggested C++ interface:**
```cpp
UINTERFACE(MinimalAPI, BlueprintType)
class UBPI_Interactable : public UInterface { GENERATED_BODY() };

class IBPI_Interactable
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category="Default")
    void Interact();
};
```
```

---

## 步骤 4：在 Cursor 中编写 C++ 

### 方式 A：MCP（推荐）

1. 配置 `.cursor/mcp.json` 指向 `mcp_server/server.py`
2. 在 Cursor 对话中：
   > 先调用 export_for_cursor 导出 /Game 下蓝图上下文，然后根据 cursor_blueprint_context.md 为 BP_Enemy 编写对应 C++ 类

3. Cursor 规则已内置：`.cursor/rules/aiuebridge-cpp-codegen.mdc`

### 方式 B：手动引用文件

1. 在 UE 中执行 `export_for_cursor`
2. 在 Cursor 中 `@Saved/AIUEBridge/cursor_blueprint_context.md`
3. 提示：
   > 根据此蓝图 schema，在 Source/AIUEBridgeTest/ 下创建 AEnemyCharacter C++ 类，实现 BPI_Interactable

### 方式 C：Web GUI

1. `python web_app.py` → http://127.0.0.1:8080
2. 输入：`导出 /Game 下所有蓝图给 Cursor，然后告诉我 C++ 类应该怎么命名`

---

## 步骤 5：编译与关联

1. Cursor 生成 `.h` / `.cpp` 到 `Source/<Module>/`
2. UE 编辑器 → Compile
3. 可选：将 Blueprint 父类 Reparent 到新 C++ 类
4. 再次 `export_for_cursor` 验证 schema 一致性

---

## Cursor 对话模板

```
1. 调用 scan_blueprint_assets 扫描 /Game
2. 调用 export_for_cursor 写入 Saved/AIUEBridge/
3. 读取 markdown_output_path
4. 为 BP_XXX 创建等价 C++ 类：
   - 匹配变量名与类型
   - 实现已挂载的 Blueprint Interface
   - 使用 UE 5.3 规范
   - 文件放到 Source/AIUEBridgeTest/Public 和 Private
```

---

## 设计原则

| 原则 | 说明 |
|------|------|
| UE 是执行者 | 蓝图/接口创建由 UE API 完成 |
| Export 是翻译层 | 将 uasset 结构转为 Cursor 可读的 C++ 提示 |
| Cursor 是编写者 | 根据 schema 生成 `.h/.cpp`，不直接改 uasset |
| 名称一致 | C++ 与 Blueprint 成员名默认保持一致 |

---

## 相关文件

- 项目总览与 Tool 速查表：[../README.md](../README.md)
- Python 层说明：[../mcp_server/README.md](../mcp_server/README.md)
- Cursor 规则：`.cursor/rules/aiuebridge-cpp-codegen.mdc`
- MCP 配置：`.cursor/mcp.json.example`
- 插件实现：`Plugins/AIUEBridge/Source/AIUEBridge/Private/AIBlueprintSchemaTools.cpp`
