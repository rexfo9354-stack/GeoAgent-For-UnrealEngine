#!/usr/bin/env python3
"""
AIUEBridge MCP Server

将 UE 插件的 15 个 Tool 暴露为标准 MCP 协议（stdio）。
可用于 Cursor，也可用于任何支持 MCP 的客户端。

用法:
  python server.py
"""

from __future__ import annotations

import asyncio
import json
import sys
from typing import Any

from mcp.server import Server
from mcp.server.stdio import stdio_server
from mcp.types import TextContent, Tool

from tools_schema import to_mcp_tools
from ue_bridge_client import UEBridgeClient

app = Server("aiue-bridge")
client = UEBridgeClient()


def _format_result(result: dict[str, Any]) -> str:
    return json.dumps(result, ensure_ascii=False, indent=2)


@app.list_tools()
async def list_tools() -> list[Tool]:
    mcp_tools = []
    for t in to_mcp_tools():
        mcp_tools.append(
            Tool(
                name=t["name"],
                description=t["description"],
                inputSchema=t["inputSchema"],
            )
        )
    return mcp_tools


@app.call_tool()
async def call_tool(name: str, arguments: dict[str, Any] | None) -> list[TextContent]:
    if not client.is_available():
        error = {
            "success": False,
            "message": (
                "无法连接 AIUEBridge。请确认 UE 编辑器已启动且插件 HTTP 服务运行在 "
                f"{client.base_url}"
            ),
        }
        return [TextContent(type="text", text=_format_result(error))]

    result = client.execute(name, arguments or {})
    return [TextContent(type="text", text=_format_result(result))]


async def main() -> None:
    async with stdio_server() as (read_stream, write_stream):
        await app.run(read_stream, write_stream, app.create_initialization_options())


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        sys.exit(0)
