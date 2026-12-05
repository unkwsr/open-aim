#!/usr/bin/env python3
"""MCP stdio server over the VALORANT asset index (tools/asset_index/assetdb.py).

Register it with any MCP client (Claude Code, Codex, a local Qwen agent runner):
    command: python   args: ["tools/asset_index/mcp_server.py"]   cwd: the AimVal repo

Newline-delimited JSON-RPC 2.0 on stdin and stdout. Read only. No dependencies.
"""
from __future__ import annotations

import json
import sys
from pathlib import Path
from typing import Any, Callable

sys.path.insert(0, str(Path(__file__).resolve().parent))
import assetdb  # noqa: E402
import fxsummary  # noqa: E402

PROTOCOL = "2024-11-05"
_db: assetdb.Db | None = None


def db() -> assetdb.Db:
    global _db
    if _db is None:
        _db = assetdb.Db(assetdb.default_db())
    return _db


def _str(desc: str) -> dict[str, Any]:
    return {"type": "string", "description": desc}


TOOLS: list[dict[str, Any]] = [
    {"name": "find_skin",
     "description": "Find skins by display name, codename or weapon (e.g. 'kuronami vandal' -> codename Ninja).",
     "inputSchema": {"type": "object", "properties": {"query": _str("words to match")}, "required": ["query"]}},
    {"name": "skin_card",
     "description": "Codename, folder, levels, chromas with material overrides, and the FXC blueprints, "
                    "particle systems, meshes, montages and sounds one skin reaches.",
     "inputSchema": {"type": "object", "properties": {"skin": _str("display name, codename words or primary asset")},
                     "required": ["skin"]}},
    {"name": "skin_assets",
     "description": "Every package a skin reaches, optionally one kind: " + ", ".join(
         sorted([*assetdb.KINDS, "other"])) + ". own=true keeps only the skin folder.",
     "inputSchema": {"type": "object", "properties": {
         "skin": _str("skin query"), "kind": _str("asset kind"),
         "own": {"type": "boolean", "description": "only packages under the skin folder"}},
         "required": ["skin"]}},
    {"name": "package_deps",
     "description": "Packages one package references (hard imports and soft paths).",
     "inputSchema": {"type": "object", "properties": {
         "package": _str("/Game/... package name"), "depth": {"type": "integer", "minimum": 1, "maximum": 4}},
         "required": ["package"]}},
    {"name": "package_rdeps",
     "description": "Packages that reference one package (within the indexed skin walks).",
     "inputSchema": {"type": "object", "properties": {
         "package": _str("/Game/... package name"), "depth": {"type": "integer", "minimum": 1, "maximum": 4}},
         "required": ["package"]}},
    {"name": "search_packages",
     "description": "Regex over all package names in the game files.",
     "inputSchema": {"type": "object", "properties": {
         "pattern": _str("case-insensitive regex"), "limit": {"type": "integer", "maximum": 1000}},
         "required": ["pattern"]}},
    {"name": "export_plan",
     "description": "Extract.exe regex that exports every package one skin reaches.",
     "inputSchema": {"type": "object", "properties": {"skin": _str("skin query")}, "required": ["skin"]}},
    {"name": "fx_summary",
     "description": "Compact facts from packages (FXC blueprints, montages, particle systems, chroma blueprints): "
                    "particle components with socket and location/rotation/scale, notifies with time and "
                    "socket, emitter meshes and materials. Reads the paks and caches the JSON.",
     "inputSchema": {"type": "object", "properties": {
         "packages": {"type": "array", "items": {"type": "string"}, "description": "/Game/... package names"}},
         "required": ["packages"]}},
]


def call(name: str, args: dict[str, Any]) -> Any:
    d = db()
    if name == "find_skin":
        return [dict(display=r["display"], codename=r["codename"], weapon=r["weapon"], root=r["root"])
                for r in d.find_skins(args["query"])]
    if name == "skin_card":
        return d.skin_card(d.one_skin(args["skin"]))
    if name == "skin_assets":
        skin = d.one_skin(args["skin"])
        found = assetdb.rows(d.reach(skin["name"], args.get("kind")))
        if args.get("own"):
            found = [r for r in found if r["pkg"].lower().startswith(skin["root"].lower() + "/")]
        return found
    if name in ("package_deps", "package_rdeps"):
        return d.deps(args["package"], int(args.get("depth", 1)), reverse=name == "package_rdeps")
    if name == "search_packages":
        return assetdb.rows(d.search(args["pattern"], int(args.get("limit", 200))))
    if name == "export_plan":
        return d.plan(d.one_skin(args["skin"]))
    if name == "fx_summary":
        return fxsummary.summarize(args["packages"])
    raise KeyError(name)


def reply(msg_id: Any, result: Any = None, error: dict[str, Any] | None = None) -> None:
    body: dict[str, Any] = {"jsonrpc": "2.0", "id": msg_id}
    if error:
        body["error"] = error
    else:
        body["result"] = result
    sys.stdout.write(json.dumps(body, ensure_ascii=False) + "\n")
    sys.stdout.flush()


HANDLERS: dict[str, Callable[[dict[str, Any]], Any]] = {
    "initialize": lambda p: {"protocolVersion": p.get("protocolVersion", PROTOCOL),
                             "capabilities": {"tools": {}},
                             "serverInfo": {"name": "valorant-assets", "version": "1.0"}},
    "tools/list": lambda p: {"tools": TOOLS},
    "ping": lambda p: {},
}


def main() -> int:
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            msg = json.loads(line)
        except json.JSONDecodeError:
            reply(None, error={"code": -32700, "message": "parse error"})
            continue
        method, msg_id, params = msg.get("method"), msg.get("id"), msg.get("params") or {}
        if msg_id is None:
            continue  # notification
        if method == "tools/call":
            try:
                result = call(params.get("name", ""), params.get("arguments") or {})
                text = json.dumps(result, ensure_ascii=False, separators=(",", ":"))
                reply(msg_id, {"content": [{"type": "text", "text": text}]})
            except (SystemExit, KeyError, ValueError, OSError) as error:
                reply(msg_id, {"content": [{"type": "text", "text": f"error: {error}"}], "isError": True})
            continue
        handler = HANDLERS.get(method)
        if handler is None:
            reply(msg_id, error={"code": -32601, "message": f"unknown method {method}"})
        else:
            reply(msg_id, handler(params))
    return 0


if __name__ == "__main__":
    sys.exit(main())
