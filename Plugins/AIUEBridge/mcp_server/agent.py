"""AIUEBridge 对话 Agent — CLI 与 Web 共用。"""

from __future__ import annotations

import json
import re
from dataclasses import dataclass, field
from typing import Any
from uuid import uuid4

import httpx

from config import AppConfig, get_config, get_ollama_model, pin_ollama_model, sync_ollama_model, is_ollama_model_pinned
from tools_schema import TOOL_DEFINITIONS
from ue_bridge_client import UEBridgeClient


@dataclass
class ToolExecution:
    tool: str
    params: dict[str, Any]
    result: dict[str, Any]
    success: bool


@dataclass
class ChatResponse:
    reply: str
    tool_executions: list[ToolExecution] = field(default_factory=list)
    error: str | None = None


class ChatSession:
    def __init__(self, session_id: str | None = None, config: AppConfig | None = None):
        self.session_id = session_id or str(uuid4())
        self.config = config or get_config()
        self.ue_client = UEBridgeClient(self.config.ue_bridge_url, self.config.ue_bridge_timeout)
        self.messages: list[dict[str, Any]] = [
            {"role": "system", "content": self.config.system_prompt}
        ]

    def reset(self) -> None:
        self.messages = [{"role": "system", "content": self.config.system_prompt}]

    def chat(self, user_message: str) -> ChatResponse:
        self.messages.append({"role": "user", "content": user_message})
        executions: list[ToolExecution] = []

        try:
            reply = self._process_loop(executions)
            self.messages.append({"role": "assistant", "content": reply})
            return ChatResponse(reply=reply, tool_executions=executions)
        except httpx.HTTPError as exc:
            self.messages.pop()
            return ChatResponse(reply="", error=f"Ollama 请求失败: {exc}")

    def _ollama_chat(self, tools: list[dict[str, Any]] | None = None) -> dict[str, Any]:
        payload: dict[str, Any] = {
            "model": get_ollama_model(),
            "messages": self.messages,
            "stream": False,
        }
        if tools:
            payload["tools"] = tools

        with httpx.Client(timeout=self.config.ollama_timeout) as client:
            resp = client.post(f"{self.config.ollama_url}/api/chat", json=payload)
            resp.raise_for_status()
            return resp.json()

    @staticmethod
    def _normalize_tool_call_obj(obj: Any) -> tuple[str, dict[str, Any]] | None:
        """兼容多种模型伪工具调用 JSON：tool/params、name/arguments、function 包装。"""
        if not isinstance(obj, dict):
            return None

        # {"function": {"name": "...", "arguments": {...}}}
        if isinstance(obj.get("function"), dict):
            obj = obj["function"]

        name = obj.get("name") or obj.get("tool") or obj.get("tool_name")
        if not name or not isinstance(name, str):
            return None

        raw_args = obj.get("arguments", obj.get("params", obj.get("parameters", {})))
        if isinstance(raw_args, str):
            try:
                params = json.loads(raw_args) if raw_args.strip() else {}
            except json.JSONDecodeError:
                params = {}
        elif isinstance(raw_args, dict):
            params = raw_args
        else:
            params = {}
        return name.strip(), params

    @classmethod
    def _extract_json_tool_call(cls, text: str) -> tuple[str, dict[str, Any]] | None:
        """从模型纯文本回复中提取工具调用（当 Ollama 未返回 structured tool_calls 时）。"""
        if not text or not text.strip():
            return None

        # 优先匹配完整 JSON 对象（含 name/arguments 或 tool/params）
        candidates: list[str] = []
        for match in re.finditer(r"\{[^{}]*(?:\{[^{}]*\}[^{}]*)*\}", text, re.DOTALL):
            candidates.append(match.group(0))
        fenced = re.findall(r"```(?:json)?\s*(\{.*?\})\s*```", text, re.DOTALL)
        candidates.extend(fenced)

        for raw in candidates:
            try:
                obj = json.loads(raw)
            except json.JSONDecodeError:
                continue
            parsed = cls._normalize_tool_call_obj(obj)
            if parsed:
                return parsed

        # 兼容：ronics {"name":"scan_blueprint_assets","arguments":{...}}
        loose = re.search(
            r'(?:ronics|tool_call|function_call)?\s*'
            r'\{\s*"name"\s*:\s*"([^"]+)"\s*,\s*"arguments"\s*:\s*(\{.*?\})\s*\}',
            text,
            re.DOTALL | re.IGNORECASE,
        )
        if loose:
            try:
                return loose.group(1).strip(), json.loads(loose.group(2))
            except json.JSONDecodeError:
                pass

        legacy = re.search(
            r'\{\s*"tool"\s*:\s*"([^"]+)"\s*,\s*"params"\s*:\s*(\{.*?\})\s*\}',
            text,
            re.DOTALL,
        )
        if legacy:
            try:
                return legacy.group(1).strip(), json.loads(legacy.group(2))
            except json.JSONDecodeError:
                pass

        return None

    def _run_tool(self, tool_name: str, params: dict[str, Any], executions: list[ToolExecution]) -> dict[str, Any]:
        result = self.ue_client.execute(tool_name, params)
        executions.append(
            ToolExecution(
                tool=tool_name,
                params=params,
                result=result,
                success=bool(result.get("success")),
            )
        )
        return result

    def _process_loop(self, executions: list[ToolExecution]) -> str:
        for _ in range(self.config.max_tool_rounds):
            response = self._ollama_chat(tools=TOOL_DEFINITIONS)
            message = response.get("message", {})
            tool_calls = message.get("tool_calls") or []

            if tool_calls:
                self.messages.append(message)
                for call in tool_calls:
                    fn = call.get("function", {})
                    tool_name = fn.get("name", "")
                    raw_args = fn.get("arguments", "{}")
                    try:
                        params = json.loads(raw_args) if isinstance(raw_args, str) else raw_args
                    except json.JSONDecodeError:
                        params = {}
                    result = self._run_tool(tool_name, params, executions)
                    self.messages.append(
                        {"role": "tool", "content": json.dumps(result, ensure_ascii=False)}
                    )
                continue

            content = message.get("content", "") or ""
            if content:
                parsed = self._extract_json_tool_call(content)
                if parsed:
                    tool_name, params = parsed
                    # 模型把工具调用写进了正文（如 qwen 输出 "ronics {\"name\":...}"）
                    result = self._run_tool(tool_name, params, executions)
                    self.messages.append(
                        {
                            "role": "assistant",
                            "content": f"调用工具 {tool_name}",
                            "tool_calls": [
                                {
                                    "function": {
                                        "name": tool_name,
                                        "arguments": params,
                                    }
                                }
                            ],
                        }
                    )
                    self.messages.append(
                        {
                            "role": "tool",
                            "content": json.dumps(result, ensure_ascii=False),
                        }
                    )
                    continue
                return content.strip()

            return "（模型未返回内容）"

        return "（达到最大工具调用轮数，请简化请求后重试）"


class SessionStore:
    def __init__(self) -> None:
        self._sessions: dict[str, ChatSession] = {}

    def get_or_create(self, session_id: str | None = None) -> ChatSession:
        if session_id and session_id in self._sessions:
            return self._sessions[session_id]
        session = ChatSession(session_id)
        self._sessions[session.session_id] = session
        return session

    def reset(self, session_id: str) -> ChatSession | None:
        session = self._sessions.get(session_id)
        if session:
            session.reset()
        return session

    def clear_all(self) -> None:
        self._sessions.clear()


def check_ollama(config: AppConfig | None = None) -> dict[str, Any]:
    cfg = config or get_config()
    try:
        with httpx.Client(timeout=5.0) as client:
            tags_resp = client.get(f"{cfg.ollama_url}/api/tags")
            tags_resp.raise_for_status()
            tags_data = tags_resp.json()
            models = [m.get("name", "") for m in tags_data.get("models", []) if m.get("name")]

            running_models: list[str] = []
            try:
                ps_resp = client.get(f"{cfg.ollama_url}/api/ps")
                if ps_resp.status_code == 200:
                    ps_data = ps_resp.json()
                    running_models = [
                        m.get("name", "") for m in ps_data.get("models", []) if m.get("name")
                    ]
            except httpx.HTTPError:
                pass

            active_model = sync_ollama_model(models, running_models)

            return {
                "ok": True,
                "models": models,
                "running_models": running_models,
                "active_model": active_model,
                "configured_model": cfg.ollama_model,
                "pinned": is_ollama_model_pinned(),
            }
    except httpx.HTTPError as exc:
        return {"ok": False, "error": str(exc)}


def load_ollama_model(model: str, config: AppConfig | None = None) -> dict[str, Any]:
    """预加载 Ollama 模型到内存（等效于 ollama run <model> 的加载阶段）。"""
    cfg = config or get_config()
    model = model.strip()
    if not model:
        return {"ok": False, "error": "模型名不能为空"}

    payload = {
        "model": model,
        "messages": [{"role": "user", "content": "ping"}],
        "stream": False,
        "keep_alive": cfg.ollama_keep_alive,
        "options": {"num_predict": 1},
    }

    try:
        with httpx.Client(timeout=cfg.ollama_timeout) as client:
            resp = client.post(f"{cfg.ollama_url}/api/chat", json=payload)
            resp.raise_for_status()
            data = resp.json()
            return {
                "ok": True,
                "model": model,
                "loaded": True,
                "keep_alive": cfg.ollama_keep_alive,
                "load_duration_ms": data.get("load_duration"),
                "total_duration_ms": data.get("total_duration"),
            }
    except httpx.HTTPError as exc:
        return {"ok": False, "model": model, "error": str(exc)}


def unload_ollama_model(model: str, config: AppConfig | None = None) -> dict[str, Any]:
    """从 Ollama 内存卸载模型（keep_alive=0）。"""
    cfg = config or get_config()
    model = model.strip()
    if not model:
        return {"ok": False, "error": "模型名不能为空"}

    payload = {
        "model": model,
        "prompt": "",
        "stream": False,
        "keep_alive": 0,
    }

    try:
        with httpx.Client(timeout=cfg.ollama_timeout) as client:
            resp = client.post(f"{cfg.ollama_url}/api/generate", json=payload)
            resp.raise_for_status()
            return {"ok": True, "model": model, "loaded": False, "unloaded": True}
    except httpx.HTTPError as exc:
        return {"ok": False, "model": model, "error": str(exc)}


def delete_ollama_model(model: str, config: AppConfig | None = None) -> dict[str, Any]:
    """从本机删除 Ollama 模型（等效 ollama rm）。"""
    cfg = config or get_config()
    model = model.strip()
    if not model:
        return {"ok": False, "error": "模型名不能为空"}

    try:
        with httpx.Client(timeout=120.0) as client:
            resp = client.request(
                "DELETE",
                f"{cfg.ollama_url}/api/delete",
                json={"name": model},
            )
            resp.raise_for_status()
            return {"ok": True, "model": model, "deleted": True}
    except httpx.HTTPError as exc:
        return {"ok": False, "model": model, "error": str(exc)}


def check_ue(config: AppConfig | None = None) -> dict[str, Any]:
    cfg = config or get_config()
    client = UEBridgeClient(cfg.ue_bridge_url, cfg.ue_bridge_timeout)
    try:
        health = client.health()
        return {"ok": client.is_available(), "health": health}
    except httpx.HTTPError as exc:
        return {"ok": False, "error": str(exc)}


async def iter_ollama_pull(model: str, config: AppConfig | None = None):
    """流式转发 Ollama /api/pull 进度（NDJSON 行）。"""
    cfg = config or get_config()
    model = model.strip()
    if not model:
        yield json.dumps({"error": "模型名不能为空"}, ensure_ascii=False) + "\n"
        return

    timeout = httpx.Timeout(connect=10.0, read=None, write=30.0, pool=10.0)
    try:
        async with httpx.AsyncClient(timeout=timeout) as client:
            async with client.stream(
                "POST",
                f"{cfg.ollama_url}/api/pull",
                json={"name": model, "stream": True},
            ) as resp:
                if resp.status_code != 200:
                    body = (await resp.aread()).decode("utf-8", errors="replace")
                    yield json.dumps(
                        {"error": body or f"Ollama 返回 HTTP {resp.status_code}"},
                        ensure_ascii=False,
                    ) + "\n"
                    return
                async for line in resp.aiter_lines():
                    if line.strip():
                        yield line + "\n"
    except httpx.HTTPError as exc:
        yield json.dumps({"error": str(exc)}, ensure_ascii=False) + "\n"
