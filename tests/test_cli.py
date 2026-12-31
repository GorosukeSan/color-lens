"""The command line: answers, file names and rejected input. Needs no desktop."""
import os
import unittest

from support import HOME, cli, read_png, write_png

RED, GREEN = (200, 30, 30), (30, 140, 30)


class Sheets(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.picture = HOME / "two colors.png"
        write_png(cls.picture, 200, 100, ([RED] * 100 + [GREEN] * 100) * 100)

    def test_standard_sheet(self):
        answer = cli("sheet", self.picture)
        self.assertEqual(answer["output"], str(HOME / "two colors.cvd.png"))
        self.assertEqual((answer["tiles"], answer["columns"], answer["tile_width"], answer["tile_height"]), (5, 3, 200, 100))
        self.assertEqual((answer["simulate"], answer["correct"], answer["severity"]), (True, False, 100))
        width, height, _ = read_png(answer["output"])
        self.assertEqual((width, height), (answer["width"], answer["height"]))

    def test_corrections_stand_under_their_simulations(self):
        out = HOME / "both.png"
        answer = cli("sheet", self.picture, "--correct", "--no-labels", "--out", out)
        self.assertEqual((answer["tiles"], answer["columns"]), (8, 5))
        width, _, pixels = read_png(out)
        gap = (width - 5 * 200) // 6
        single = HOME / "single.png"
        cli("filter", self.picture, "--filter", "deutan", "--correct", "--out", single)
        want = read_png(single)[2][50 * 200 + 50]
        x, y = gap + 2 * (200 + gap) + 50, gap + 100 + gap + 50
        self.assertEqual(pixels[y * width + x], want)

    def test_correct_only_and_columns(self):
        answer = cli("sheet", self.picture, "--correct-only", "--columns", 2, "--tile-width", 64, "--out", HOME / "c.png")
        self.assertEqual((answer["tiles"], answer["columns"], answer["tile_width"], answer["simulate"]), (4, 2, 64, False))

    def test_filter_file_name(self):
        self.assertEqual(cli("filter", self.picture, "--filter", "T")["output"], str(HOME / "two colors.tritan.png"))
        self.assertEqual(cli("filter", self.picture, "--filter", "protanomaly", "--correct")["output"],
                         str(HOME / "two colors.protan.correct.png"))

    def test_transparency_becomes_white(self):
        source, out = HOME / "clear.png", HOME / "clear.out.png"
        write_png(source, 1, 1, [(0, 0, 0, 0)], channels=4)
        cli("filter", source, "--filter", "none", "--out", out)
        self.assertEqual(read_png(out)[2], [(255, 255, 255)])

    def test_only_png_names_are_written(self):
        for command in (["sheet", self.picture, "--out"], ["filter", self.picture, "--out"],
                        ["snapshot", "--title", "x", "--out"], ["snapshot", "--title", "x", "--save-original"]):
            for name in ("x.jpg", "x", "x.png.bak"):
                self.assertIn("has to end in .png", cli(*command, HOME / name)["error"])
                self.assertFalse((HOME / name).exists())
        self.assertTrue(cli("filter", self.picture, "--out", HOME / "upper.PNG")["ok"])

    def test_a_failure_leaves_no_file_behind(self):
        before = sorted(os.listdir(HOME))
        self.assertFalse(cli("sheet", HOME / "missing.png")["ok"])
        self.assertFalse(cli("sheet", self.picture, "--out", HOME / "missing" / "x.png")["ok"])
        self.assertEqual(sorted(os.listdir(HOME)), before)


class RejectedInput(unittest.TestCase):
    def reject(self, text, *arguments):
        answer = cli(*arguments)
        self.assertFalse(answer["ok"], answer)
        self.assertIn(text, answer["error"])

    def test_messages(self):
        self.reject("no command")
        self.reject("unknown command", "paint")
        self.reject("unknown option", "sheet", "a.png", "--severty", "50")
        self.reject("needs a value", "sheet", "a.png", "--out")
        self.reject("needs a value", "sheet", "a.png", "--out", "--correct")
        self.reject("from 0 to 100", "filter", "a.png", "--severity", "101")
        self.reject("from 0 to 100", "filter", "a.png", "--severity", "half")
        self.reject("unknown --filter", "filter", "a.png", "--filter", "purple")
        for kind in ("achroma", "none"):
            self.reject("protan, deutan and tritan only", "filter", "a.png", "--filter", kind, "--correct")
            self.reject("protan, deutan and tritan only", "lens", "--title", "x", "--filter", kind, "--correct")
        self.reject("with a window only", "lens", "--screen", "--compare")
        self.reject("unexpected argument", "sheet", "a.png", "b.png")
        self.reject("usage: sheet <image>", "sheet")
        self.reject("either --screen or", "lens")
        self.reject("either --screen or", "lens", "--screen", "--title", "x")
        self.reject("exclude each other", "lens-set", "--simulate", "--correct")
        self.reject("no visible window matches", "lens", "--title", "no window has this title 5d1c")
        self.reject("no window with hwnd", "snapshot", "--hwnd", "0xZZ")

    def test_no_sheet_refuses_the_options_of_the_sheet(self):
        for option in (["--out", "x.png"], ["--out", "x.jpg"], ["--severity", "50"], ["--correct"], ["--no-labels"]):
            self.reject(f"{option[0]} has no effect with --no-sheet", "snapshot", "--title", "x", "--no-sheet", *option)

    def test_a_failed_snapshot_creates_no_folder(self):
        folder = HOME / "not yet"
        answer = cli("snapshot", "--title", "no window has this title 5d1c", home=folder)
        self.assertIn("no visible window matches", answer["error"])
        self.assertFalse(folder.exists())

    def test_without_a_gui(self):
        self.assertEqual(cli("status"), {"ok": True, "gui_running": False})
        self.assertTrue(cli("quit")["ok"])
        self.reject("not running", "lens-set", "--severity", "10")
        self.reject("not running", "lens-stop")

    def test_help_lists_every_command(self):
        commands = [line.split()[0] for line in cli("--help")["commands"]]
        self.assertEqual(commands, ["windows", "sheet", "snapshot", "filter", "lens", "lens-set", "lens-stop", "status", "quit"])


if __name__ == "__main__":
    unittest.main()
