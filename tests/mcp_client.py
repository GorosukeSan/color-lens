"""A minimal MCP client that starts the server the way Claude Code does."""
import json
import subprocess
import sys

from support import ENVIRONMENT, ROOT


class McpClient:
    def __init__(self, environment=ENVIRONMENT, server=ROOT / "mcp" / "server.py"):
        self.process = subprocess.Popen([sys.executable, server], env=environment,
                                        stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        self.id = 0

    def send(self, message):
        self.process.stdin.write(json.dumps(message).encode() + b"\n")
        self.process.stdin.flush()

    def request(self, method, params=None):
        self.id += 1
        self.send({"jsonrpc": "2.0", "id": self.id, "method": method, "params": {} if params is None else params})
        answer = json.loads(self.process.stdout.readline())
        assert answer["id"] == self.id, answer
        return answer

    def tool(self, name, **arguments):
        """The JSON answer of a tool, and the kinds of content that came with it."""
        result = self.request("tools/call", {"name": name, "arguments": arguments})["result"]
        answer = json.loads(result["content"][0]["text"])
        assert result["isError"] == (not answer["ok"]), result
        return answer, [part["type"] for part in result["content"]]

    def close(self):
        self.process.stdin.close()
        self.process.stdout.close()
        self.process.wait(10)
