# SPDX-License-Identifier: MIT
"""A minimal MCP server over Streamable HTTP, for tst_mcp. Standard library only.

Usage: python3 mcp_server.py   (prints the port on stdout, then serves until killed)

Tools: add (JSON reply), echo (SSE reply), fail (isError), plain_text (text content, not JSON).
The session id issued by `initialize` is required on every later request.
"""
import json
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

SESSION = "test-session-1"
TOOLS = [{"name": n, "inputSchema": {"type": "object"}} for n in ("add", "echo", "fail", "plain_text")]


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def reply(self, status, body=None, sse=False, headers=None):
        self.send_response(status)
        for k, v in (headers or {}).items():
            self.send_header(k, v)
        if body is None:
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        data = json.dumps(body)
        payload = (f"event: message\ndata: {data}\n\n" if sse else data).encode()
        self.send_header("Content-Type", "text/event-stream" if sse else "application/json")
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

    def do_POST(self):
        msg = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))) or b"{}")
        method, mid = msg.get("method"), msg.get("id")
        if method == "initialize":
            return self.reply(200, {"jsonrpc": "2.0", "id": mid, "result": {
                "protocolVersion": "2025-06-18", "capabilities": {"tools": {}},
                "serverInfo": {"name": "test", "version": "1"}}}, headers={"Mcp-Session-Id": SESSION})
        if self.headers.get("Mcp-Session-Id") != SESSION:
            return self.reply(400, {"jsonrpc": "2.0", "id": mid, "error": {"code": -32000, "message": "missing session"}})
        if method == "notifications/initialized":
            return self.reply(202)
        if method == "tools/list":
            return self.reply(200, {"jsonrpc": "2.0", "id": mid, "result": {"tools": TOOLS}})
        if method == "tools/call":
            name, args = msg["params"]["name"], msg["params"].get("arguments", {})
            if name == "add":
                return self.reply(200, {"jsonrpc": "2.0", "id": mid, "result": {
                    "content": [{"type": "text", "text": json.dumps({"sum": args["a"] + args["b"]})}],
                    "structuredContent": {"sum": args["a"] + args["b"]}}})
            if name == "echo":
                return self.reply(200, {"jsonrpc": "2.0", "id": mid, "result": {
                    "content": [{"type": "text", "text": json.dumps(args)}]}}, sse=True)
            if name == "fail":
                return self.reply(200, {"jsonrpc": "2.0", "id": mid, "result": {
                    "content": [{"type": "text", "text": "quota exceeded"}], "isError": True}})
            if name == "plain_text":
                return self.reply(200, {"jsonrpc": "2.0", "id": mid, "result": {
                    "content": [{"type": "text", "text": "hello"}]}})
            return self.reply(200, {"jsonrpc": "2.0", "id": mid, "error": {"code": -32602, "message": f"Unknown tool: {name}"}})
        return self.reply(200, {"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": "method not found"}})


server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
print(server.server_address[1], flush=True)
server.serve_forever()
