"""AIUEBridge Tool 定义 — MCP Server 与 Ollama Agent 共用。"""

from __future__ import annotations

from typing import Any

# Ollama / OpenAI function-calling 格式
TOOL_DEFINITIONS: list[dict[str, Any]] = [
    {
        "type": "function",
        "function": {
            "name": "list_assets",
            "description": "扫描 UE Content 目录下的原始资产列表（平铺）。若需分类列出 Blueprint/Input/Widget/Interface 等，请优先用 scan_blueprint_assets。",
            "parameters": {
                "type": "object",
                "properties": {
                    "path": {"type": "string", "description": "内容路径，默认 /Game"},
                    "recursive": {"type": "boolean", "description": "是否递归扫描"},
                    "class_filter": {"type": "string", "description": "按类名过滤（可选）"},
                },
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "get_asset_info",
            "description": "获取单个 UE 资产的详细信息",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string", "description": "资产完整路径"},
                },
                "required": ["asset_path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "search_assets",
            "description": "按名称或路径模糊搜索 UE 资产",
            "parameters": {
                "type": "object",
                "properties": {
                    "query": {"type": "string", "description": "搜索关键词"},
                    "path": {"type": "string", "description": "搜索范围，默认 /Game"},
                },
                "required": ["query"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "create_blueprint",
            "description": "创建新的 Blueprint 资产",
            "parameters": {
                "type": "object",
                "properties": {
                    "name": {"type": "string", "description": "蓝图名称"},
                    "path": {"type": "string", "description": "保存路径，默认 /Game"},
                    "parent_class": {"type": "string", "description": "父类，默认 Actor"},
                },
                "required": ["name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "read_blueprint",
            "description": "解析 Blueprint 结构（组件、变量、函数、Graph 节点）",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string", "description": "蓝图资产路径"},
                },
                "required": ["asset_path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "add_component",
            "description": "向 Blueprint 添加组件",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string"},
                    "component_class": {"type": "string", "description": "如 StaticMeshComponent"},
                    "component_name": {"type": "string"},
                },
                "required": ["asset_path", "component_class", "component_name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "add_variable",
            "description": "向 Blueprint 添加成员变量",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string"},
                    "var_name": {"type": "string"},
                    "var_type": {"type": "string", "description": "bool/int/float/string/vector 等"},
                },
                "required": ["asset_path", "var_name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "add_function",
            "description": "向 Blueprint 添加函数 Graph",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string"},
                    "function_name": {"type": "string"},
                },
                "required": ["asset_path", "function_name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "compile_blueprint",
            "description": "编译 Blueprint",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string"},
                },
                "required": ["asset_path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "configure_game_mode",
            "description": "配置 GameMode 蓝图 Classes 面板默认类（DefaultPawnClass、PlayerControllerClass 等）。类可用蓝图路径如 /Game/BP_Pawn，或原生类名如 Pawn。",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {
                        "type": "string",
                        "description": "GameMode 蓝图路径，如 /Game/BP_GameMode2",
                    },
                    "default_pawn_class": {"type": "string", "description": "如 /Game/BP_Pawn"},
                    "player_controller_class": {"type": "string", "description": "如 /Game/BP_PlayerController"},
                    "replay_spectator_player_controller_class": {"type": "string"},
                    "game_state_class": {"type": "string"},
                    "player_state_class": {"type": "string"},
                    "hud_class": {"type": "string"},
                    "spectator_class": {"type": "string"},
                    "game_session_class": {"type": "string"},
                    "server_stat_replicator_class": {"type": "string"},
                },
                "required": ["asset_path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "set_project_default_game_mode",
            "description": "写入项目设置 Maps & Modes 的 GlobalDefaultGameMode（DefaultEngine.ini）。可选同时设置 GameDefaultMap。",
            "parameters": {
                "type": "object",
                "properties": {
                    "game_mode_path": {
                        "type": "string",
                        "description": "GameMode 蓝图或类路径，如 /Game/BP_GameMode2",
                    },
                    "game_default_map": {
                        "type": "string",
                        "description": "可选，默认地图路径，如 /Game/NewMap3",
                    },
                },
                "required": ["game_mode_path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "set_blueprint_defaults",
            "description": "设置蓝图 Class Defaults（CDO）属性。用于给 BP_Pawn 赋值 DefaultMappingContext、DragAction 等 Object 引用，也支持 float/bool/int/string。",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {
                        "type": "string",
                        "description": "蓝图路径，如 /Game/BP_Pawn",
                    },
                    "properties": {
                        "type": "array",
                        "description": "要写入的属性列表",
                        "items": {
                            "type": "object",
                            "properties": {
                                "name": {
                                    "type": "string",
                                    "description": "UPROPERTY 名，如 DefaultMappingContext",
                                },
                                "value": {
                                    "description": "属性值：资产路径字符串，或 number/bool/string",
                                },
                            },
                            "required": ["name", "value"],
                        },
                    },
                },
                "required": ["asset_path", "properties"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "scan_blueprint_assets",
            "description": "【推荐】扫描并分类梳理 /Game 下与蓝图工作流相关的全部资产：Blueprint 类、Blueprint Interface、Widget Blueprint、Enum、Struct、Input Action、Input Mapping Context、DataTable。用户说「列出蓝图资产」时应用此工具，并在回复中按类别完整列出所有结果。",
            "parameters": {
                "type": "object",
                "properties": {
                    "path": {"type": "string", "description": "扫描路径，默认 /Game"},
                    "recursive": {"type": "boolean", "description": "是否递归"},
                    "include_details": {"type": "boolean", "description": "是否包含 parent_class 等详情"},
                },
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "read_blueprint_interface",
            "description": "读取 Blueprint Interface 函数列表及 C++ UINTERFACE 骨架",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string", "description": "BPI 资产路径"},
                },
                "required": ["asset_path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "create_blueprint_interface",
            "description": "创建 Blueprint Interface (BPI) 资产",
            "parameters": {
                "type": "object",
                "properties": {
                    "name": {"type": "string"},
                    "path": {"type": "string", "description": "默认 /Game/Interfaces"},
                },
                "required": ["name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "add_interface_function",
            "description": "向 Blueprint Interface 添加函数",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string"},
                    "function_name": {"type": "string"},
                },
                "required": ["asset_path", "function_name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "export_for_cursor",
            "description": "导出蓝图/接口/映射等为 Cursor 可读的 Markdown+JSON，用于 C++ 代码生成",
            "parameters": {
                "type": "object",
                "properties": {
                    "path": {"type": "string", "description": "扫描路径，默认 /Game"},
                    "asset_path": {"type": "string", "description": "可选，仅导出单个资产"},
                    "format": {"type": "string", "description": "markdown / json / both，默认 both"},
                    "write_to_file": {"type": "boolean", "description": "是否写入 Saved/AIUEBridge/，默认 true"},
                    "max_assets": {"type": "integer", "description": "最多导出蓝图数，默认 50"},
                },
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "create_widget",
            "description": "创建 Widget Blueprint（含 Canvas 根节点）",
            "parameters": {
                "type": "object",
                "properties": {
                    "name": {"type": "string"},
                    "path": {"type": "string", "description": "默认 /Game/UI"},
                },
                "required": ["name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "add_widget_node",
            "description": "向 Widget Blueprint 添加 UI 节点",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string"},
                    "widget_name": {"type": "string"},
                    "widget_class": {"type": "string", "description": "默认 TextBlock"},
                    "parent_name": {"type": "string", "description": "父节点名（可选）"},
                },
                "required": ["asset_path", "widget_name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "create_input_action",
            "description": "创建 Enhanced Input Action 资产",
            "parameters": {
                "type": "object",
                "properties": {
                    "name": {"type": "string"},
                    "path": {"type": "string"},
                    "value_type": {
                        "type": "string",
                        "description": "Boolean / Axis1D / Axis2D / Axis3D",
                    },
                    "consume_input": {"type": "boolean"},
                    "triggers": {
                        "type": "array",
                        "items": {"type": "string"},
                        "description": "如 InputTriggerPressed",
                    },
                    "modifiers": {
                        "type": "array",
                        "items": {"type": "string"},
                        "description": "如 InputModifierNegate",
                    },
                },
                "required": ["name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "read_input_action",
            "description": "读取 Input Action 的 ValueType、Triggers、Modifiers 等配置",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string", "description": "如 /Game/Input/DragAction"},
                },
                "required": ["asset_path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "create_input_mapping",
            "description": "创建 Input Mapping Context 资产",
            "parameters": {
                "type": "object",
                "properties": {
                    "name": {"type": "string"},
                    "path": {"type": "string"},
                    "mappings": {
                        "type": "array",
                        "description": "创建时一次性绑定按键",
                        "items": {
                            "type": "object",
                            "properties": {
                                "action_path": {"type": "string"},
                                "key": {"type": "string", "description": "如 LeftMouseButton、Mouse2D"},
                                "triggers": {"type": "array", "items": {"type": "string"}},
                                "modifiers": {"type": "array", "items": {"type": "string"}},
                            },
                            "required": ["action_path", "key"],
                        },
                    },
                },
                "required": ["name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "read_input_mapping",
            "description": "读取 Input Mapping Context 的按键绑定（Action + Key + Triggers/Modifiers）",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string", "description": "如 /Game/Input/IMC_Default"},
                },
                "required": ["asset_path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "add_input_mapping",
            "description": "向 Input Mapping Context 添加 Action 与 Key 的绑定",
            "parameters": {
                "type": "object",
                "properties": {
                    "mapping_context_path": {"type": "string", "description": "如 /Game/Input/IMC_Default"},
                    "action_path": {"type": "string", "description": "如 /Game/Input/DragAction"},
                    "key": {"type": "string", "description": "如 LeftMouseButton、MouseWheelAxis"},
                    "triggers": {"type": "array", "items": {"type": "string"}},
                    "modifiers": {"type": "array", "items": {"type": "string"}},
                },
                "required": ["mapping_context_path", "action_path", "key"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "remove_input_mapping",
            "description": "从 Input Mapping Context 删除绑定。提供 key 则只删该键；不提供 key 则删除该 Action 的全部按键。",
            "parameters": {
                "type": "object",
                "properties": {
                    "mapping_context_path": {
                        "type": "string",
                        "description": "如 /Game/IMC_Default",
                    },
                    "action_path": {
                        "type": "string",
                        "description": "如 /Game/LookAction",
                    },
                    "key": {
                        "type": "string",
                        "description": "可选，如 Mouse2D；省略则删除该 Action 全部映射",
                    },
                },
                "required": ["mapping_context_path", "action_path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "create_gameplay_tag",
            "description": "注册 Gameplay Tag",
            "parameters": {
                "type": "object",
                "properties": {
                    "tag": {"type": "string", "description": "如 Ability.Attack"},
                },
                "required": ["tag"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "create_datatable",
            "description": "创建 DataTable 资产",
            "parameters": {
                "type": "object",
                "properties": {
                    "name": {"type": "string"},
                    "path": {"type": "string"},
                    "row_struct": {"type": "string"},
                },
                "required": ["name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "create_dataasset",
            "description": "创建 DataAsset 资产",
            "parameters": {
                "type": "object",
                "properties": {
                    "name": {"type": "string"},
                    "path": {"type": "string"},
                    "asset_class": {"type": "string"},
                },
                "required": ["name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "fix_broken_graph_nodes",
            "description": "删除蓝图/关卡蓝图中失效的 CallFunction 等编译错误节点并重新编译。修之前建议先 backup_blueprint_graph。",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string", "description": "蓝图或地图路径，如 /Game/Map/NewMap"},
                },
                "required": ["asset_path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "create_user_defined_enum",
            "description": "创建 UserDefinedEnum。",
            "parameters": {
                "type": "object",
                "properties": {
                    "name": {"type": "string"},
                    "path": {"type": "string", "description": "如 /Game/Enum_98"},
                    "enumerators": {
                        "type": "array",
                        "items": {"type": "string"},
                        "description": "枚举项显示名列表",
                    },
                },
                "required": ["name"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "refresh_blueprint_nodes",
            "description": "刷新蓝图所有节点引脚（ReconstructNode）。优先于删除坏节点。",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string"},
                },
                "required": ["asset_path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "backup_blueprint_graph",
            "description": "备份蓝图/关卡 .uasset/.umap，并导出 graph_summary.json 到 Saved/AIUEBridge/blueprint_backups/。",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string"},
                },
                "required": ["asset_path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "restore_blueprint_graph",
            "description": "从 backup_blueprint_graph 生成的 backup_dir 恢复资产文件。",
            "parameters": {
                "type": "object",
                "properties": {
                    "backup_dir": {"type": "string", "description": "备份目录路径"},
                    "asset_path": {"type": "string", "description": "可选，用于定位恢复目标"},
                },
                "required": ["backup_dir"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "add_graph_node",
            "description": "向蓝图图添加节点：custom_event / call_function / variable_get / variable_set。",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string"},
                    "node_type": {
                        "type": "string",
                        "description": "custom_event | call_function | variable_get | variable_set",
                    },
                    "graph": {"type": "string", "description": "默认 EventGraph"},
                    "event_name": {"type": "string"},
                    "function_name": {"type": "string"},
                    "member_parent": {"type": "string", "description": "call_function 的类/蓝图路径，可选"},
                    "variable_name": {"type": "string"},
                    "pos_x": {"type": "number"},
                    "pos_y": {"type": "number"},
                },
                "required": ["asset_path", "node_type"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "connect_pins",
            "description": "按节点标题与引脚名连接蓝图引脚。",
            "parameters": {
                "type": "object",
                "properties": {
                    "asset_path": {"type": "string"},
                    "graph": {"type": "string"},
                    "from_node": {"type": "string"},
                    "from_pin": {"type": "string"},
                    "to_node": {"type": "string"},
                    "to_pin": {"type": "string"},
                    "from_node_index": {"type": "integer"},
                    "to_node_index": {"type": "integer"},
                },
                "required": ["asset_path", "from_node", "from_pin", "to_node", "to_pin"],
            },
        },
    },
]


def to_mcp_tools() -> list[dict[str, Any]]:
    """转换为 MCP list_tools 所需的 Tool 描述。"""
    tools = []
    for item in TOOL_DEFINITIONS:
        fn = item["function"]
        tools.append(
            {
                "name": fn["name"],
                "description": fn["description"],
                "inputSchema": fn["parameters"],
            }
        )
    return tools
