"""AIUEBridge Web / CLI 统一配置。"""

from __future__ import annotations

import os
from dataclasses import dataclass
from pathlib import Path

from dotenv import load_dotenv

_ENV_PATH = Path(__file__).parent / ".env"
load_dotenv(_ENV_PATH)


def _env_bool(key: str, default: bool) -> bool:
    raw = os.environ.get(key)
    if raw is None:
        return default
    return raw.strip().lower() in {"1", "true", "yes", "on"}


@dataclass(frozen=True)
class AppConfig:
    # UE 插件
    ue_bridge_url: str
    ue_bridge_timeout: float

    # Ollama
    ollama_url: str
    ollama_model: str
    ollama_timeout: float
    ollama_keep_alive: str

    # Web GUI
    web_host: str
    web_port: int
    web_debug: bool

    # Agent
    max_tool_rounds: int
    system_prompt: str

    # Shell（本地 CMD）
    shell_enabled: bool
    shell_cwd: str
    shell_timeout: float

    # 项目浏览器（磁盘扫描）
    ue_project_path: str
    project_allow_roots: str
    project_max_file_bytes: int

    @classmethod
    def load(cls) -> AppConfig:
        web_host = os.environ.get("WEB_HOST", "127.0.0.1")
        mcp_root = str(Path(__file__).parent.resolve())
        shell_default = web_host.strip() in {"127.0.0.1", "localhost", "::1"}
        return cls(
            ue_bridge_url=os.environ.get("UE_BRIDGE_URL", "http://127.0.0.1:8765").rstrip("/"),
            ue_bridge_timeout=float(os.environ.get("UE_BRIDGE_TIMEOUT", "60")),
            ollama_url=os.environ.get("OLLAMA_URL", "http://127.0.0.1:11434").rstrip("/"),
            ollama_model=os.environ.get("OLLAMA_MODEL", "qwen2.5:7b"),
            ollama_timeout=float(os.environ.get("OLLAMA_TIMEOUT", "120")),
            ollama_keep_alive=os.environ.get("OLLAMA_KEEP_ALIVE", "24h"),
            web_host=web_host,
            web_port=int(os.environ.get("WEB_PORT", "8080")),
            web_debug=_env_bool("WEB_DEBUG", False),
            max_tool_rounds=int(os.environ.get("MAX_TOOL_ROUNDS", "8")),
            system_prompt=os.environ.get(
                "SYSTEM_PROMPT",
                """你是 AIUEBridge 助手，负责将用户的自然语言请求转化为 Unreal Engine 编辑器操作。

规则：
1. 使用提供的工具函数来操作 UE，不要假装已经执行。
2. 创建蓝图后，记住返回的 asset_path，后续操作使用完整路径。
3. 路径使用 /Game/... 格式。
4. 若用户请求不明确，先询问必要信息（名称、路径、类型）。
5. 操作完成后，用简洁中文总结结果。
6. 若无法连接 UE 或工具失败，如实告知用户。
7. 用户要求「列出 /Game 下蓝图/资产」时，必须调用 scan_blueprint_assets（不要用 list_assets 的 Blueprint 过滤），并在回复中按类别完整列出：Blueprint 类、Blueprint Interface、Widget Blueprint、Input Action、Input Mapping Context、Enum、Struct、DataTable 等，不要只列 BP_ 开头的蓝图类。

可用工具涵盖：资产扫描、蓝图创建/读取/修改、GameMode 类默认配置、Widget、Input、DataTable、GameplayTag 等。""",
            ),
            shell_enabled=_env_bool("ENABLE_SHELL", shell_default),
            shell_cwd=os.environ.get("SHELL_CWD", mcp_root),
            shell_timeout=float(os.environ.get("SHELL_TIMEOUT", "120")),
            ue_project_path=os.environ.get("UE_PROJECT_PATH", "").strip(),
            project_allow_roots=os.environ.get("PROJECT_ALLOW_ROOTS", "").strip(),
            project_max_file_bytes=int(os.environ.get("PROJECT_MAX_FILE_BYTES", "524288")),
        )

    def public_dict(self) -> dict:
        """返回可暴露给前端的非敏感配置。"""
        return {
            "ue_bridge_url": self.ue_bridge_url,
            "ollama_url": self.ollama_url,
            "ollama_model": self.ollama_model,
            "web_host": self.web_host,
            "web_port": self.web_port,
            "max_tool_rounds": self.max_tool_rounds,
            "shell_enabled": self.shell_enabled,
            "shell_cwd": self.shell_cwd,
            "ue_project_path": self.ue_project_path,
        }


_cached_config: AppConfig | None = None
_runtime_ollama_model: str | None = None
_model_pinned: bool = False


def get_ollama_model() -> str:
    """返回当前用于对话的 Ollama 模型名。"""
    if _runtime_ollama_model:
        return _runtime_ollama_model
    return get_config().ollama_model


def pin_ollama_model(model: str) -> str:
    """用户手动指定模型（不再自动跟随 Ollama 运行中的模型）。"""
    global _runtime_ollama_model, _model_pinned
    _runtime_ollama_model = model.strip()
    _model_pinned = True
    return _runtime_ollama_model


def sync_ollama_model(installed: list[str], running: list[str]) -> str:
    """根据 Ollama 状态同步活跃模型；未手动锁定时跟随运行中的模型。"""
    global _runtime_ollama_model
    cfg_model = get_config().ollama_model

    if not _model_pinned and running:
        _runtime_ollama_model = running[0]
    elif _runtime_ollama_model is None:
        if cfg_model in installed:
            _runtime_ollama_model = cfg_model
        elif installed:
            _runtime_ollama_model = installed[0]

    if _runtime_ollama_model and installed and _runtime_ollama_model not in installed:
        _runtime_ollama_model = installed[0]

    return get_ollama_model()


def is_ollama_model_pinned() -> bool:
    return _model_pinned


def clear_ollama_model_override() -> None:
    global _runtime_ollama_model, _model_pinned
    _runtime_ollama_model = None
    _model_pinned = False


def get_config() -> AppConfig:
    """返回当前配置（首次调用时从 .env 加载）。"""
    global _cached_config
    if _cached_config is None:
        load_dotenv(_ENV_PATH)
        _cached_config = AppConfig.load()
    return _cached_config


def reload_config() -> AppConfig:
    """重新读取 mcp_server/.env 并更新运行时配置。"""
    global _cached_config
    load_dotenv(_ENV_PATH, override=True)
    _cached_config = AppConfig.load()
    clear_ollama_model_override()
    return _cached_config


CONFIG = get_config()
