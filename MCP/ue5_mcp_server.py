"""
Killer3K MCP Server - Bridges Claude Code to UE5 Editor via HTTP.

The UE5 Killer3K plugin runs an HTTP server on port 8559.
This MCP server fetches available tools from UE5 and proxies
tool calls from Claude Code to the editor.

Usage:
  pip install -r requirements.txt
  python ue5_mcp_server.py
"""

import asyncio
import json
import sys
from typing import Any

import httpx
from mcp.server import Server
from mcp.server.stdio import stdio_server
from mcp.types import Tool, TextContent

UE_API_BASE = "http://localhost:8559/api"
app = Server("killer3k-ue5")

# Cache tools fetched from UE5
_cached_tools: list[dict] | None = None


async def _fetch_ue_tools() -> list[dict]:
    """Fetch tool definitions from UE5 HTTP Bridge."""
    global _cached_tools
    if _cached_tools is not None:
        return _cached_tools
    try:
        async with httpx.AsyncClient() as client:
            resp = await client.get(
                f"{UE_API_BASE}/tools", timeout=5
            )
            data = resp.json()
            _cached_tools = data.get("tools", [])
            return _cached_tools
    except Exception as e:
        print(f"[MCP] Failed to fetch tools from UE5: {e}", file=sys.stderr)
        return []


@app.list_tools()
async def list_tools() -> list[Tool]:
    ue_tools = await _fetch_ue_tools()
    tools = []
    for t in ue_tools:
        tools.append(
            Tool(
                name=t["name"],
                description=t.get("description", ""),
                inputSchema=t.get("input_schema", {"type": "object", "properties": {}}),
            )
        )
    return tools


@app.call_tool()
async def call_tool(name: str, arguments: dict[str, Any]) -> list[TextContent]:
    """Forward tool call to UE5 HTTP Bridge."""
    # Invalidate cache so next list_tools picks up any new tools
    global _cached_tools
    _cached_tools = None

    try:
        async with httpx.AsyncClient() as client:
            resp = await client.post(
                f"{UE_API_BASE}/execute",
                json={"tool": name, "input": arguments},
                timeout=30,
            )
            result = resp.json()
    except httpx.ConnectError:
        return [
            TextContent(
                type="text",
                text="ERROR: Cannot connect to UE5 Editor. Make sure Unreal Editor is running with the Killer3K plugin loaded.",
            )
        ]
    except Exception as e:
        return [TextContent(type="text", text=f"ERROR: {e}")]

    success = result.get("success", False)
    msg = result.get("result", "No result")
    status = "OK" if success else "FAILED"
    return [TextContent(type="text", text=f"[{status}] {msg}")]


async def main():
    async with stdio_server() as (read_stream, write_stream):
        await app.run(read_stream, write_stream, app.create_initialization_options())


if __name__ == "__main__":
    asyncio.run(main())
