"""The MCP server: protocol, tool list and the tools that work on files. Needs no desktop."""
import json
import random
import shutil
import unittest

from mcp_client import McpClient
from support import CLI, ENVIRONMENT, HOME, ROOT, write_png


class Server(unittest.TestCase):
    def setUp(self):
        self.client = McpClient()
        self.addCleanup(lambda: self.client.close())
        self.picture = HOME / "mcp.png"
        write_png(self.picture, 40, 20, [(200, 40, 40)] * 800)

    def test_handshake(self):
        result = self.client.request("initialize", {"protocolVersion": "2025-06-18"})["result"]
        self.assertEqual(result["protocolVersion"], "2025-06-18")
        self.assertEqual(result["serverInfo"], {"name": "color-lens", "version": (ROOT / "VERSION").read_text().strip()})
        self.client.send({"jsonrpc": "2.0", "method": "notifications/initialized"})  # must not be answered
        self.assertEqual(self.client.request("ping")["result"], {})
        self.assertEqual(self.client.request("resources/list")["error"]["code"], -32601)

    def test_tool_list(self):
        tools = self.client.request("tools/list")["result"]["tools"]
        self.assertEqual([tool["name"] for tool in tools],
                         ["list_windows", "make_comparison_sheet", "snapshot_window", "filter_image", "start_lens", "set_lens",
                          "stop_lens", "lens_status", "quit_gui"])
        for tool in tools:
            self.assertTrue(tool["description"])
            self.assertIs(tool["inputSchema"]["additionalProperties"], False)
            self.assertLessEqual(set(tool["inputSchema"]["required"]), set(tool["inputSchema"]["properties"]))

    def test_sheet(self):
        answer, kinds = self.client.tool("make_comparison_sheet", image=str(self.picture), severity=60, tile_width=64,
                                         include_correction=True, labels=False, output=str(HOME / "mcp.sheet.png"))
        self.assertEqual((answer["severity"], answer["tile_width"], answer["tiles"]), (60, 64, 8))
        self.assertEqual(kinds, ["text", "image"])

    def test_filter(self):
        answer, kinds = self.client.tool("filter_image", image=str(self.picture), filter="tritan", mode="correct",
                                         return_image=False)
        self.assertEqual((answer["filter"], answer["mode"], kinds), ("tritan", "correct", ["text"]))

    def test_errors(self):
        self.assertIn("cannot open image", self.client.tool("make_comparison_sheet", image=str(HOME / "none.png"))[0]["error"])
        self.assertIn("missing: image", self.client.tool("filter_image", filter="protan")[0]["error"])
        self.assertIn("unknown tool", self.client.tool("paint")[0]["error"])
        self.assertIn("either --screen or", self.client.tool("start_lens")[0]["error"])

    def test_nothing_ends_the_server(self):
        for params in ([], [1], "text", 5, {"name": "lens_status", "arguments": "text"}, {"name": "lens_status", "arguments": [1]},
                       {"name": ["lens_status"]}, {}):
            self.assertEqual(self.client.request("tools/call", params)["error"]["code"], -32602, params)
        self.assertIn("unknown tool", self.client.tool("\ud800")[0]["error"])
        for path in ("a\0b.png", "\ud800.png"):
            self.assertFalse(self.client.tool("make_comparison_sheet", image=path)[0]["ok"])
        self.assertEqual(self.client.request(["ping"])["error"]["code"], -32601)
        self.client.process.stdin.write(b"[" * 200_000 + b"\n")
        self.client.process.stdin.flush()
        self.assertEqual(json.loads(self.client.process.stdout.readline())["error"]["code"], -32700)
        self.assertEqual(self.client.request("ping")["result"], {})

    def test_arguments_are_checked(self):
        def error(**arguments):
            return self.client.tool("filter_image", **{"image": str(self.picture), "filter": "protan", **arguments})[0]["error"]

        self.assertIn("mode must be one of: simulate, correct", error(mode="corrected"))
        self.assertIn("filter must be one of", error(filter="red"))
        self.assertIn("unknown argument: severty", error(severty=50))
        self.assertIn("severity must be from 0 to 100", error(severity=101))
        for value in (50.5, "50", True):
            self.assertIn("severity must be an integer", error(severity=value))
        self.assertIn("return_image must be a boolean", error(return_image="no"))
        self.assertIn("protan, deutan and tritan only", error(filter="achroma", mode="correct"))
        answer, _ = self.client.tool("filter_image", image=str(self.picture), filter="protan", severity=50.0, mode=None)
        self.assertEqual((answer["severity"], answer["mode"]), (50, "simulate"))

    def test_a_large_picture_is_not_dropped_silently(self):
        noise, side = random.Random(1).randbytes(1300 * 1300 * 3), 1300
        source = HOME / "noise.png"
        write_png(source, side, side, [noise[i:i + 3] for i in range(0, len(noise), 3)])
        answer, kinds = self.client.tool("filter_image", image=str(source), filter="none")
        self.assertEqual(kinds, ["text"])
        self.assertIn("more than the 4 MiB", answer["image_not_returned"])
        self.assertNotIn("tile_width", answer["image_not_returned"])
        answer, kinds = self.client.tool("make_comparison_sheet", image=str(source), tile_width=1300, columns=1)
        self.assertEqual(kinds, ["text"])
        self.assertIn("tile_width", answer["image_not_returned"])

    def test_programs_of_another_version_are_refused(self):
        root = HOME / "newer plugin"
        shutil.copytree(ROOT / "mcp", root / "mcp")
        (root / "VERSION").write_text("99.0.0\n")
        client = McpClient(server=root / "mcp" / "server.py")
        self.addCleanup(client.close)
        error = client.tool("filter_image", image=str(self.picture), filter="protan")[0]["error"]
        for part in (str(CLI), "99.0.0", (ROOT / "VERSION").read_text().strip(), "setup.ps1"):
            self.assertIn(part, error)
        # What finds a running filter and turns it off works with every version.
        self.assertEqual(client.tool("lens_status")[0], {"ok": True, "gui_running": False})
        self.assertIn("not running", client.tool("stop_lens")[0]["error"])
        self.assertTrue(client.tool("quit_gui")[0]["ok"])
        (root / "VERSION").write_text((ROOT / "VERSION").read_text())
        client = McpClient(server=root / "mcp" / "server.py")
        self.addCleanup(client.close)
        self.assertTrue(client.tool("filter_image", image=str(self.picture), filter="protan")[0]["ok"])

    def test_without_the_program(self):
        client = McpClient(dict(ENVIRONMENT, COLOR_LENS_EXE=str(HOME / "missing.exe")))
        self.addCleanup(client.close)
        self.assertIn("setup.ps1", client.tool("lens_status")[0]["error"])

    def test_plugin_files_agree(self):
        version = (ROOT / "VERSION").read_text().strip()
        self.assertEqual(json.loads((ROOT / ".claude-plugin" / "plugin.json").read_text())["version"], version)
        self.assertIn(f"## {version}", (ROOT / "CHANGELOG.md").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
