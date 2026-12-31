#!/usr/bin/env python3
"""
AIUEBridge Web GUI — 浏览器聊天界面

用法:
  python web_app.py
  浏览器打开 http://127.0.0.1:8080
"""

from __future__ import annotations

import argparse
import asyncio
import os
import subprocess
import sys
from pathlib import Path
from typing import Any

import uvicorn
from fastapi import FastAPI, HTTPException
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import FileResponse, StreamingResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, Field

from agent import SessionStore, check_ollama, check_ue, delete_ollama_model, iter_ollama_pull, load_ollama_model, unload_ollama_model
from config import AppConfig, get_config, get_ollama_model, pin_ollama_model, reload_config
from project_scanner import (
    ProjectScannerError,
    read_project_text_file,
    scan_project_tree,
    scanner_config_from_env,
    validate_project_root,
)
from shell_runner import run_shell_command
from ue_bridge_client import UEBridgeClient

STATIC_DIR = Path(__file__).parent / "static"
session_store = SessionStore()


class ChatRequest(BaseModel):
    message: str = Field(..., min_length=1)
    session_id: str | None = None


class ChatResponseModel(BaseModel):
    session_id: str
    reply: str
    tool_executions: list[dict[str, Any]]
    error: str | None = None


class ResetRequest(BaseModel):
    session_id: str


class SetOllamaModelRequest(BaseModel):
    model: str = Field(..., min_length=1)


class ShellRunRequest(BaseModel):
    command: str = Field(..., min_length=1, max_length=4000)


class OllamaPullRequest(BaseModel):
    model: str = Field(..., min_length=1, max_length=200)


class OllamaDeleteRequest(BaseModel):
    model: str = Field(..., min_length=1, max_length=200)


class ToolExecuteRequest(BaseModel):
    tool: str = Field(..., min_length=1, max_length=100)
    params: dict[str, Any] = Field(default_factory=dict)


class ProjectOpenRequest(BaseModel):
    path: str = Field(..., min_length=1, max_length=1024)


class BlueprintExportRequest(BaseModel):
    name: str = Field(..., min_length=1, max_length=200)
    content: str = Field(..., min_length=1)
    asset_path: str = Field(default="", max_length=1024)


class BlueprintExportBatchRequest(BaseModel):
    items: list[BlueprintExportRequest] = Field(..., min_length=1)
    # 来自「项目」页打开输入框，保存到 {project_root}/Content
    project_root: str = Field(..., min_length=1, max_length=1024)


def _safe_blueprint_filename(name: str) -> str:
    """卡片名称 → 安全的 .txt 文件名（始终以 .txt 结尾）。"""
    cleaned = "".join(ch if ch not in '<>:"/\\|?*' else "_" for ch in name.strip())
    cleaned = cleaned.strip(". ") or "blueprint"
    stem = Path(cleaned).stem or cleaned
    return f"{stem}.txt"


def _is_under(child: Path, parent: Path) -> bool:
    try:
        child.resolve().relative_to(parent.resolve())
        return True
    except ValueError:
        return False


def _resolve_content_export_dir(project_root: str) -> Path:
    root = Path(project_root.strip()).expanduser().resolve()
    if not root.is_dir():
        raise HTTPException(status_code=400, detail=f"项目目录不存在: {root}")
    uprojects = list(root.glob("*.uproject"))
    if not uprojects:
        raise HTTPException(status_code=400, detail="请先在打开输入框填入有效的 UE 项目根目录")
    content_dir = (root / "Content" / "BP_Code").resolve()
    if not _is_under(content_dir, root):
        raise HTTPException(status_code=400, detail="非法项目路径")
    content_dir.mkdir(parents=True, exist_ok=True)
    return content_dir


def export_blueprint_code(
    name: str,
    content: str,
    asset_path: str = "",
    export_dir: Path | None = None,
) -> dict[str, Any]:
    if export_dir is None:
        raise HTTPException(status_code=400, detail="缺少导出目录")
    filename = _safe_blueprint_filename(name)
    target = (export_dir / filename).resolve()
    if not _is_under(target, export_dir):
        raise HTTPException(status_code=400, detail="非法文件名")
    header = ""
    if asset_path:
        header = f"// asset_path: {asset_path}\n// name: {name}\n\n"
    target.write_text(header + content, encoding="utf-8")
    return {
        "ok": True,
        "path": str(target),
        "dir": str(export_dir),
        "filename": filename,
    }


def export_blueprint_code_batch(
    items: list[BlueprintExportRequest],
    project_root: str,
) -> dict[str, Any]:
    export_dir = _resolve_content_export_dir(project_root)
    saved: list[dict[str, Any]] = []
    errors: list[dict[str, str]] = []
    for item in items:
        try:
            saved.append(
                export_blueprint_code(item.name, item.content, item.asset_path, export_dir)
            )
        except HTTPException as exc:
            errors.append({"name": item.name, "error": str(exc.detail)})
        except OSError as exc:
            errors.append({"name": item.name, "error": str(exc)})
    if not saved and errors:
        raise HTTPException(status_code=500, detail=errors[0]["error"])
    return {
        "ok": True,
        "count": len(saved),
        "saved": saved,
        "errors": errors,
        "dir": str(export_dir),
    }


class _ProjectSession:
    def __init__(self) -> None:
        self.root: Path | None = None
        self.tree: dict[str, Any] | None = None

    def open(self, path: str, cfg: AppConfig) -> dict[str, Any]:
        scanner_cfg = scanner_config_from_env(
            cfg.project_allow_roots,
            cfg.project_max_file_bytes,
        )
        root = validate_project_root(path, scanner_cfg)
        tree = scan_project_tree(root)
        self.root = root
        self.tree = tree
        return tree

    def close(self) -> None:
        self.root = None
        self.tree = None

    def current(self) -> dict[str, Any]:
        if not self.tree:
            raise HTTPException(status_code=404, detail="尚未打开 UE 项目")
        return self.tree

    def read_file(self, rel: str, cfg: AppConfig) -> dict[str, Any]:
        if not self.root:
            raise HTTPException(status_code=404, detail="尚未打开 UE 项目")
        scanner_cfg = scanner_config_from_env(
            cfg.project_allow_roots,
            cfg.project_max_file_bytes,
        )
        try:
            return read_project_text_file(self.root, rel, scanner_cfg)
        except ProjectScannerError as exc:
            raise HTTPException(status_code=400, detail=str(exc)) from exc


project_session = _ProjectSession()


OLLAMA_LIBRARY_URL = "https://ollama.com/library"
POPULAR_OLLAMA_MODELS: list[dict[str, str]] = [
    {"name": "qwen2.5", "label": "Qwen 2.5", "desc": "工具调用", "pull_tag": "qwen2.5:7b"},
    {"name": "llama3.1", "label": "Llama 3.1", "desc": "通用", "pull_tag": "llama3.1:8b"},
    {"name": "mistral", "label": "Mistral", "desc": "轻量", "pull_tag": "mistral:latest"},
    {"name": "deepseek-r1", "label": "DeepSeek R1", "desc": "推理", "pull_tag": "deepseek-r1:latest"},
    {"name": "codellama", "label": "Code Llama", "desc": "代码", "pull_tag": "codellama:latest"},
    {"name": "gemma2", "label": "Gemma 2", "desc": "Google", "pull_tag": "gemma2:latest"},
    {"name": "phi3", "label": "Phi-3", "desc": "小型", "pull_tag": "phi3:latest"},
    {"name": "llava", "label": "LLaVA", "desc": "多模态", "pull_tag": "llava:latest"},
]


def _restart_passthrough_args() -> list[str]:
    """保留原启动参数（去掉脚本路径本身）。"""
    script_file = Path(__file__).resolve()
    args: list[str] = []
    for arg in sys.argv[1:]:
        try:
            if Path(arg).resolve() == script_file:
                continue
        except OSError:
            pass
        args.append(arg)
    return args


def _spawn_process_restart() -> None:
    """先退出当前进程释放端口，再延迟执行 python web_app.py。"""
    script_dir = Path(__file__).parent.resolve()
    script_file = Path(__file__).resolve()
    python = sys.executable
    passthrough = _restart_passthrough_args()
    env = os.environ.copy()

    if sys.platform == "win32":
        # 写临时 bat：等待旧进程退出 → cd → python web_app.py
        bat_path = script_dir / "_restart_web_tmp.bat"
        args_line = subprocess.list2cmdline(passthrough)
        bat_body = "\r\n".join(
            [
                "@echo off",
                "rem AIUEBridge Web 自动重启脚本",
                "ping -n 3 127.0.0.1 >nul",
                f'cd /d "{script_dir}"',
                f'"{python}" "{script_file}"' + (f" {args_line}" if args_line else ""),
                f'del /f /q "{bat_path}" >nul 2>&1',
                "",
            ]
        )
        bat_path.write_text(bat_body, encoding="gbk", errors="replace")
        # start 新窗口运行 bat，避免 DETACHED 子进程静默失败
        # 语法: start "窗口标题" cmd /c bat
        subprocess.Popen(
            f'start "AIUEBridge-Web" cmd /c "{bat_path}"',
            cwd=str(script_dir),
            env=env,
            shell=True,
            close_fds=True,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
    else:
        cmd = [python, str(script_file), *passthrough]
        subprocess.Popen(
            ["bash", "-c", f"sleep 1.5 && exec \"$0\" \"$@\"", python, *cmd[1:]],
            cwd=str(script_dir),
            env=env,
            start_new_session=True,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )

    os._exit(0)


def create_app(config: AppConfig | None = None) -> FastAPI:
    fixed_config = config

    def cfg() -> AppConfig:
        return fixed_config or get_config()

    app = FastAPI(title="AIUEBridge Web GUI", version="1.0.0")

    app.add_middleware(
        CORSMiddleware,
        allow_origins=[
            f"http://{get_config().web_host}:{get_config().web_port}",
            "http://127.0.0.1:8080",
        ],
        allow_credentials=True,
        allow_methods=["*"],
        allow_headers=["*"],
    )

    @app.get("/")
    async def index() -> FileResponse:
        return FileResponse(STATIC_DIR / "index.html")

    @app.get("/api/status")
    async def status() -> dict[str, Any]:
        current = cfg()
        ue = check_ue(current)
        ollama = check_ollama(current)
        return {
            "ue": ue,
            "ollama": ollama,
            "ready": ue.get("ok") and ollama.get("ok"),
        }

    @app.get("/api/config")
    async def get_config_api() -> dict[str, Any]:
        current = cfg()
        data = current.public_dict()
        data["active_model"] = get_ollama_model()
        return data

    @app.get("/api/ollama/library")
    async def ollama_library_links() -> dict[str, Any]:
        return {
            "library_url": OLLAMA_LIBRARY_URL,
            "popular": [
                {
                    "name": item["name"],
                    "label": item["label"],
                    "desc": item["desc"],
                    "url": f"{OLLAMA_LIBRARY_URL}/{item['name']}",
                    "pull_tag": item.get("pull_tag", f"{item['name']}:latest"),
                }
                for item in POPULAR_OLLAMA_MODELS
            ],
        }

    @app.post("/api/shell/run")
    async def shell_run(body: ShellRunRequest) -> dict[str, Any]:
        current = cfg()
        if not current.shell_enabled:
            raise HTTPException(
                status_code=403,
                detail="Shell 已禁用。在 .env 中设置 ENABLE_SHELL=true（仅建议在本地 127.0.0.1 使用）",
            )
        result = run_shell_command(body.command, current.shell_cwd, current.shell_timeout)
        if result.get("error") and "exit_code" not in result:
            raise HTTPException(status_code=400, detail=result["error"])
        return result

    @app.post("/api/ollama/pull")
    async def ollama_pull(body: OllamaPullRequest) -> StreamingResponse:
        current = cfg()

        async def stream_pull():
            async for line in iter_ollama_pull(body.model, current):
                yield line

        return StreamingResponse(stream_pull(), media_type="application/x-ndjson")

    @app.post("/api/ollama/delete")
    async def ollama_delete(body: OllamaDeleteRequest) -> dict[str, Any]:
        current = cfg()
        result = delete_ollama_model(body.model, current)
        if not result.get("ok"):
            raise HTTPException(status_code=400, detail=result.get("error", "删除失败"))
        return result

    @app.post("/api/ollama/unload")
    async def ollama_unload(body: OllamaDeleteRequest) -> dict[str, Any]:
        current = cfg()
        result = unload_ollama_model(body.model, current)
        if not result.get("ok"):
            raise HTTPException(status_code=400, detail=result.get("error", "停止失败"))
        return result

    @app.post("/api/tool/execute")
    async def execute_tool(body: ToolExecuteRequest) -> dict[str, Any]:
        current = cfg()
        client = UEBridgeClient(current.ue_bridge_url, current.ue_bridge_timeout)
        if not client.is_available():
            raise HTTPException(status_code=503, detail="UE 插件未连接，请确认编辑器已启动")
        return client.execute(body.tool, body.params)

    @app.post("/api/project/open")
    async def project_open(body: ProjectOpenRequest) -> dict[str, Any]:
        current = cfg()
        try:
            return project_session.open(body.path.strip(), current)
        except ProjectScannerError as exc:
            raise HTTPException(status_code=400, detail=str(exc)) from exc

    @app.get("/api/project/current")
    async def project_current() -> dict[str, Any]:
        return project_session.current()

    @app.get("/api/project/file")
    async def project_file(rel: str) -> dict[str, Any]:
        return project_session.read_file(rel, cfg())

    @app.post("/api/project/close")
    async def project_close() -> dict[str, str]:
        project_session.close()
        return {"status": "ok"}

    @app.post("/api/blueprint/export-batch")
    async def blueprint_export_batch(body: BlueprintExportBatchRequest) -> dict[str, Any]:
        try:
            return export_blueprint_code_batch(body.items, body.project_root)
        except OSError as exc:
            raise HTTPException(status_code=500, detail=f"保存失败: {exc}") from exc

    @app.post("/api/ollama/model")
    async def set_ollama_model_api(body: SetOllamaModelRequest) -> dict[str, Any]:
        current = cfg()
        model = body.model.strip()
        active = pin_ollama_model(model)
        load_result = load_ollama_model(model, current)
        session_store.clear_all()

        if not load_result.get("ok"):
            return {
                "status": "partial",
                "active_model": active,
                "load": load_result,
                "message": (
                    f"已选定 {active}，但 Ollama 加载失败（等效 ollama run {active}）："
                    f" {load_result.get('error', '未知错误')}"
                ),
            }

        load_ms = load_result.get("load_duration_ms")
        timing = f"（加载 {load_ms}ms）" if load_ms is not None else ""
        return {
            "status": "ok",
            "active_model": active,
            "load": load_result,
            "message": f"已切换并加载模型 {active}{timing}，对话会话已清空",
        }

    @app.post("/api/reload")
    async def reload_env_config() -> dict[str, Any]:
        """重新读取 mcp_server/.env，使 Ollama / UE 等配置立即生效。"""
        if fixed_config is not None:
            raise HTTPException(status_code=400, detail="测试模式下不支持热重载")
        new_cfg = reload_config()
        session_store.clear_all()
        return {
            "status": "ok",
            "message": "已重新加载 .env，对话会话已清空",
            "config": new_cfg.public_dict(),
        }

    @app.post("/api/restart")
    async def restart_web_service() -> dict[str, str]:
        """完全重启 Web 进程（修改 WEB_PORT 等需此项）。"""
        if fixed_config is not None:
            raise HTTPException(status_code=400, detail="测试模式下不支持重启")
        asyncio.create_task(_delayed_process_restart())
        return {"status": "restarting", "message": "Web 服务正在重启…"}

    async def _delayed_process_restart() -> None:
        # 先让 HTTP 响应发出去，再拉起重启脚本并退出
        await asyncio.sleep(0.6)
        _spawn_process_restart()

    @app.get("/api/tools")
    async def list_tools() -> dict[str, Any]:
        current = cfg()
        client = UEBridgeClient(current.ue_bridge_url, current.ue_bridge_timeout)
        if not client.is_available():
            raise HTTPException(status_code=503, detail="UE 插件未连接")
        return client.list_tools()

    @app.post("/api/chat", response_model=ChatResponseModel)
    async def chat(body: ChatRequest) -> ChatResponseModel:
        session = session_store.get_or_create(body.session_id)
        result = session.chat(body.message.strip())
        return ChatResponseModel(
            session_id=session.session_id,
            reply=result.reply or result.error or "（无回复）",
            tool_executions=[
                {
                    "tool": ex.tool,
                    "params": ex.params,
                    "success": ex.success,
                    "result": ex.result,
                }
                for ex in result.tool_executions
            ],
            error=result.error,
        )

    @app.post("/api/chat/reset")
    async def reset_chat(body: ResetRequest) -> dict[str, str]:
        session_store.reset(body.session_id)
        return {"status": "ok"}

    app.mount("/static", StaticFiles(directory=str(STATIC_DIR)), name="static")
    return app


app = create_app()


def main() -> None:
    startup = get_config()
    parser = argparse.ArgumentParser(description="AIUEBridge Web GUI")
    parser.add_argument("--host", default=startup.web_host)
    parser.add_argument("--port", type=int, default=startup.web_port)
    parser.add_argument("--reload", action="store_true", default=startup.web_debug)
    args = parser.parse_args()

    print("=" * 56)
    print("  AIUEBridge Web GUI")
    print("=" * 56)
    print(f"  打开浏览器: http://{args.host}:{args.port}")
    print(f"  UE Bridge  : {startup.ue_bridge_url}")
    print(f"  Ollama     : {startup.ollama_url}  模型: {startup.ollama_model}")
    print("=" * 56)

    uvicorn.run("web_app:app", host=args.host, port=args.port, reload=args.reload)


if __name__ == "__main__":
    main()
