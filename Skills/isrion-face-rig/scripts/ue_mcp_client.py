import json
import sys
import urllib.request

URL = "http://127.0.0.1:8002/mcp"

class UEMCPClient:
    def __init__(self, url=URL, timeout=600):
        self.url = url
        self.timeout = timeout
        self.session_id = None
        self.req_id = 0
        self._init()

    def _post(self, payload, expect_response=True):
        data = json.dumps(payload).encode("utf-8")
        headers = {
            "Content-Type": "application/json",
            "Accept": "application/json, text/event-stream",
        }
        if self.session_id:
            headers["Mcp-Session-Id"] = self.session_id
        req = urllib.request.Request(self.url, data=data, headers=headers, method="POST")
        with urllib.request.urlopen(req, timeout=self.timeout) as resp:
            sid = resp.headers.get("Mcp-Session-Id")
            if sid:
                self.session_id = sid
            raw = resp.read().decode("utf-8", errors="replace")
            if not expect_response or not raw.strip():
                return None
            if raw.lstrip().startswith("event:") or raw.lstrip().startswith("data:"):
                out = None
                for line in raw.splitlines():
                    if line.startswith("data:"):
                        txt = line[5:].strip()
                        if txt:
                            out = json.loads(txt)
                return out
            return json.loads(raw)

    def _init(self):
        self.req_id += 1
        r = self._post({
            "jsonrpc": "2.0",
            "id": self.req_id,
            "method": "initialize",
            "params": {
                "protocolVersion": "2025-11-25",
                "capabilities": {},
                "clientInfo": {"name": "isrion-face-rig", "version": "1.0"}
            }
        })
        self._post({"jsonrpc": "2.0", "method": "notifications/initialized"}, expect_response=False)
        return r

    def call(self, name, arguments=None):
        self.req_id += 1
        return self._post({
            "jsonrpc": "2.0",
            "id": self.req_id,
            "method": "tools/call",
            "params": {"name": name, "arguments": arguments or {}}
        })

    def run_py(self, code):
        res = self.call("call_tool", {
            "toolset_name": "editor_toolset.toolsets.python_scripting.PythonScriptingTools",
            "tool_name": "execute_python",
            "arguments": {"script": {"content": code, "language": "Python"}}
        })
        if "result" in res and "content" in res["result"]:
            return res["result"]["content"][0].get("text", "")
        return json.dumps(res, ensure_ascii=False)

if __name__ == "__main__":
    c = UEMCPClient()
    if len(sys.argv) >= 3 and sys.argv[1] == "py":
        src = open(sys.argv[2], "r", encoding="utf-8").read() if sys.argv[2].endswith(".py") else sys.argv[2]
        print(c.run_py(src))
    else:
        print("Usage: python ue_mcp_client.py py <script.py | inline_code>")
