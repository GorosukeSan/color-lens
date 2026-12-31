"""The GUI, the window lens and the live MCP tools. Needs a desktop session:

    python tests/desktop_test.py

Opens a few small windows for about a minute. The whole-screen filter is not tested here, because it would change the
screen of the person who runs the tests.
"""
import os
import re
import shutil
import stat
import subprocess
import time
import unittest

import reference
import win32
from desktop import COLORS, INI, MARK, Gui, Swatches, setting
from mcp_client import McpClient
from support import ENVIRONMENT, GUI, HOME, cli, write_png

TARGET_WINDOW, TARGET_SCREEN, WINDOW_LIST, REFRESH, PICK = 101, 102, 103, 104, 105
VISION = {"none": 210, "protan": 211, "deutan": 212, "tritan": 213, "achroma": 214}
SIMULATE, CORRECT, SEVERITY_VALUE, SEVERITY, COMPARE = 301, 302, 304, 305, 306
START, STOP, SHORTCUT = 400, 401, 403
SHEET_FROM_WINDOW = 602
SWATCHES = f"{MARK} - Swatches"


def expected(kind, severity=100, mode="simulate"):
    return [reference.apply(color, kind, severity, mode) for color in COLORS]


class Desktop(unittest.TestCase):
    def setUp(self):
        for file in HOME.iterdir():
            file.unlink()
        INI.write_text("[sheet]\nopen=0\n")  # no picture viewer during the tests
        self.swatches = self.open(Swatches(SWATCHES, 60, 60, "topmost"))
        self.gui = self.open(Gui())

    def open(self, thing):
        self.addCleanup(thing.close)
        return thing

    def lens(self, *arguments):
        answer = cli("lens", "--title", SWATCHES, *arguments)
        self.assertTrue(answer["ok"], answer)
        return answer["state"]

    # --- the lens ---

    def test_colors_on_screen(self):
        for kind, severity, mode in (("protan", 100, "simulate"), ("deutan", 50, "simulate"), ("tritan", 100, "simulate"),
                                     ("tritan", 60, "correct"), ("deutan", 100, "correct"), ("achroma", 100, "simulate")):
            with self.subTest(kind=kind, severity=severity, mode=mode):
                state = self.lens("--filter", kind, "--severity", severity, "--" + mode, "--no-compare")
                self.assertEqual((state["running"], state["filter"], state["severity"], state["mode"]), (True, kind, severity, mode))
                self.assertTrue(self.swatches.shows(expected(kind, severity, mode)), (self.swatches.colors(), expected(kind, severity, mode)))
        self.assertFalse(cli("lens-stop")["state"]["running"])
        self.assertTrue(self.swatches.shows(COLORS), self.swatches.colors())

    def test_lens_follows_its_window(self):
        self.lens("--filter", "deutan")
        self.assertTrue(self.swatches.shows(expected("deutan")))
        position = win32.SWP_NOZORDER | win32.SWP_NOACTIVATE
        win32.user32.SetWindowPos(self.swatches.window, None, 200, 160, 600, 300, position)
        self.assertTrue(self.swatches.shows(expected("deutan")), self.swatches.colors())
        overlay = win32.user32.FindWindowW("ColorLensOpen.Overlay", None)
        self.assertTrue(win32.wait_for(lambda: win32.bounds(overlay) == win32.visible_bounds(self.swatches.window)))

    def test_compare_keeps_the_left_half(self):
        self.lens("--filter", "protan", "--compare")
        self.assertTrue(self.swatches.shows(COLORS[:3] + expected("protan")[3:]), self.swatches.colors())

    def test_lens_stops_with_its_window(self):
        self.lens("--filter", "deutan")
        win32.user32.PostMessageW(self.swatches.window, win32.WM_CLOSE, 0, 0)
        self.assertTrue(self.gui.says("the window was closed"), self.gui.message())
        self.assertFalse(self.gui.status()["running"])

    def test_lens_moves_to_another_window(self):
        other = self.open(Swatches(f"{MARK} - Other", 620, 60, "topmost"))
        self.lens("--filter", "deutan")
        self.assertTrue(cli("lens", "--title", f"{MARK} - Other")["ok"])
        self.assertTrue(other.shows(expected("deutan")))
        self.assertTrue(self.swatches.shows(COLORS))

    # --- the controls ---

    def test_controls_change_a_running_lens(self):
        self.gui.tell("--title", SWATCHES)
        win32.wait_for(lambda: self.selected() >= 0)
        win32.click(self.gui.window, VISION["tritan"])
        win32.click(self.gui.window, START)
        self.assertTrue(self.swatches.shows(expected("tritan")), self.swatches.colors())
        self.assertEqual((win32.enabled(self.gui.window, START), win32.enabled(self.gui.window, STOP)), (False, True))
        self.assertFalse(win32.enabled(self.gui.window, TARGET_SCREEN))
        self.assertIn(SWATCHES, self.gui.message())
        win32.click(self.gui.window, CORRECT)
        win32.send(self.gui.window, SEVERITY, win32.TBM_SETPOSNOTIFY, 0, 60)
        self.assertTrue(self.swatches.shows(expected("tritan", 60, "correct")), self.swatches.colors())
        self.assertEqual(win32.control_text(self.gui.window, SEVERITY_VALUE), "60% (anomalous)")
        win32.click(self.gui.window, STOP)
        self.assertTrue(self.swatches.shows(COLORS))
        self.assertTrue(win32.wait_for(lambda: win32.enabled(self.gui.window, START)))
        self.assertFalse(win32.enabled(self.gui.window, STOP))

    def test_tab_goes_around_without_changing_anything(self):
        # Started with saved values, none of them the first button of its group: a click would tidy up the Tab stops.
        self.gui.close()
        INI.write_text("[lens]\nvision=1\ncorrect=1\nscreen=1\n[sheet]\nopen=0\n")
        self.gui = self.open(Gui())
        before, visited = (INI.read_bytes(), self.gui.status()), []
        while True:
            focus = win32.focused(self.gui.window)
            if focus in visited:
                break
            visited += [focus] if focus else []
            receiver = win32.user32.GetDlgItem(self.gui.window, focus) if focus else self.gui.window
            win32.user32.PostMessageW(receiver, win32.WM_KEYDOWN, win32.VK_TAB, 0)
            self.assertTrue(win32.wait_for(lambda: win32.focused(self.gui.window) not in (None, focus)), visited)
        self.assertGreater(len(visited), 12)
        for group, stop in (({TARGET_WINDOW, TARGET_SCREEN}, TARGET_SCREEN), (set(VISION.values()), VISION["protan"]),
                            ({SIMULATE, CORRECT}, CORRECT)):
            self.assertEqual(group & set(visited), {stop})
        time.sleep(0.6)  # longer than the delay of saving
        self.assertEqual((INI.read_bytes(), self.gui.status()), before)

    def test_what_a_choice_cannot_do_is_disabled_and_comes_back(self):
        window = self.gui.window
        win32.click(window, CORRECT)
        win32.click(window, COMPARE)
        for kind in ("achroma", "none"):
            win32.click(window, VISION[kind])
            self.assertEqual((win32.enabled(window, CORRECT), win32.checked(window, SIMULATE)), (False, True))
            self.assertEqual(self.gui.status()["mode"], "simulate")
        win32.click(window, VISION["deutan"])
        self.assertEqual((win32.enabled(window, CORRECT), win32.checked(window, CORRECT)), (True, True))
        self.assertEqual(self.gui.status()["mode"], "correct")
        win32.click(window, TARGET_SCREEN)
        self.assertEqual((win32.enabled(window, COMPARE), self.gui.status()["compare"]), (False, False))
        self.assertIn("with a window only", cli("lens-set", "--compare")["error"])
        win32.click(window, TARGET_WINDOW)
        self.assertEqual((win32.enabled(window, COMPARE), self.gui.status()["compare"]), (True, True))
        win32.click(window, VISION["achroma"])
        self.assertIn("protan, deutan and tritan only", cli("lens-set", "--correct")["error"])

    def test_names_of_degrees(self):
        for severity, name in ((0, "0% (normal)"), (1, "1% (anomalous)"), (100, "100% (dichromacy)")):
            self.gui.tell("--severity", severity)
            self.assertTrue(win32.wait_for(lambda: win32.control_text(self.gui.window, SEVERITY_VALUE) == name), name)

    def selected(self):
        return win32.send(self.gui.window, WINDOW_LIST, win32.LVM_GETNEXTITEM, 2**64 - 1, win32.LVNI_SELECTED)

    def test_no_other_window_is_chosen_when_the_selected_one_closes(self):
        self.open(Swatches(f"{MARK} - Other", 620, 60))
        self.gui.tell("--title", SWATCHES)
        self.assertTrue(win32.wait_for(lambda: self.selected() >= 0))
        self.swatches.close()
        win32.click(self.gui.window, REFRESH)
        self.assertEqual((self.selected(), win32.send(self.gui.window, WINDOW_LIST, win32.LVM_GETITEMCOUNT)), (-1, 1))
        win32.click(self.gui.window, START)
        self.assertTrue(self.gui.says("select a window first"), self.gui.message())
        self.assertFalse(self.gui.status()["running"])

    def test_picking_ignores_windows_that_are_not_listed(self):
        # Some window of the person at the screen is in front; it is not in the list and must stay untouched.
        win32.click(self.gui.window, PICK)
        self.assertTrue(self.gui.says("Bring the window to the front"))
        self.assertTrue(win32.wait_for(lambda: "cannot be selected" in self.gui.message(), 6), self.gui.message())

    def test_keys(self):
        for digit, kind in zip("12345", VISION):
            win32.user32.PostMessageW(win32.user32.GetDlgItem(self.gui.window, REFRESH), win32.WM_KEYDOWN, ord(digit), 0)
            self.assertTrue(win32.wait_for(lambda: self.gui.status()["filter"] == kind), kind)

    def test_shortcut_that_is_taken(self):
        win32.user32.RegisterHotKey.argtypes = None
        taken = 0x87  # F24 with Ctrl+Alt, which no keyboard sends
        self.assertTrue(win32.user32.RegisterHotKey(None, 1, 3, taken))
        self.addCleanup(win32.user32.UnregisterHotKey, None, 1)
        control = win32.user32.GetDlgItem(self.gui.window, SHORTCUT)
        win32.user32.SendMessageW(control, win32.HKM_SETHOTKEY, 6 << 8 | taken, 0)
        win32.user32.SendMessageW(self.gui.window, 0x111, win32.EN_CHANGE << 16 | SHORTCUT, control)
        self.assertTrue(self.gui.says("used by another program"), self.gui.message())
        win32.user32.SendMessageW(control, win32.HKM_SETHOTKEY, 6 << 8 | 0x86, 0)  # F23
        win32.user32.SendMessageW(self.gui.window, 0x111, win32.EN_CHANGE << 16 | SHORTCUT, control)
        self.assertEqual(self.gui.message(), "")
        self.assertTrue(win32.wait_for(lambda: setting("shortcut") == (6 << 8 | 0x86)))

    # --- sheets ---

    def test_sheets_of_a_window_are_all_kept(self):
        self.gui.tell("--title", SWATCHES)
        win32.wait_for(lambda: self.selected() >= 0)
        for count in (1, 2):
            win32.click(self.gui.window, SHEET_FROM_WINDOW)
            self.assertTrue(win32.wait_for(lambda: len(list(HOME.glob("*_window.cvd*.png"))) == count), self.gui.message())
        self.assertTrue(self.gui.says("Sheet saved"))

    def test_snapshot(self):
        answer = cli("snapshot", "--title", SWATCHES, "--save-original", "1", "--no-labels")
        self.assertTrue(answer["ok"], answer)
        left, top, right, bottom = win32.visible_bounds(self.swatches.window)
        self.assertEqual((answer["input_width"], answer["input_height"]), (right - left, bottom - top))
        self.assertEqual(sorted(os.path.dirname(answer[key]) for key in ("original", "output")), [str(HOME)] * 2)

    def test_a_relative_path_is_that_of_the_caller(self):
        folder = HOME.parent / (HOME.name + "-pictures")
        folder.mkdir()
        self.addCleanup(shutil.rmtree, folder)
        write_png(folder / "a picture.png", 40, 20, [(200, 40, 40)] * 800)
        subprocess.run([GUI, "a picture.png"], cwd=folder, env=ENVIRONMENT, timeout=20, check=True)
        self.assertTrue(win32.wait_for((folder / "a picture.cvd.png").exists), self.gui.message())

    # --- settings ---

    def test_settings_survive_a_killed_program(self):
        win32.click(self.gui.window, VISION["protan"])
        win32.click(self.gui.window, COMPARE)
        self.assertTrue(win32.wait_for(lambda: setting("vision") == 1 and setting("compare") == 1))
        self.gui.process.kill()
        self.gui.process.wait()
        # The state file of the killed one is still there; the next one must not be taken for it.
        self.assertEqual(cli("status"), {"ok": True, "gui_running": False})
        again = self.open(Gui())
        self.assertEqual((again.status()["filter"], again.status()["compare"]), ("protan", True))

    def test_settings_that_cannot_be_saved(self):
        win32.click(self.gui.window, VISION["protan"])
        win32.wait_for(lambda: setting("vision") == 1)
        os.chmod(INI, stat.S_IREAD)
        self.addCleanup(os.chmod, INI, stat.S_IWRITE)
        win32.click(self.gui.window, VISION["deutan"])
        self.assertTrue(self.gui.says("cannot be saved"), self.gui.message())

    # --- other processes ---

    def test_a_failed_start_is_reported(self):
        answer = cli("lens", "--hwnd", hex(self.gui.window))  # its own window is not in the list
        self.assertFalse(answer["ok"], answer)
        self.assertIn("cannot be selected", answer["error"])

    def test_a_failed_command_leaves_the_running_lens_alone(self):
        self.lens("--filter", "deutan")
        for arguments in (["lens", "--hwnd", hex(self.gui.window)], ["lens-set", "--filter", "achroma", "--correct"]):
            self.assertFalse(cli(*arguments)["ok"])
            state = self.gui.status()
            self.assertEqual((state["running"], state["title"], state["filter"]), (True, SWATCHES, "deutan"))
        self.gui.tell("--title", "no window has this title 5d1c", "--start")
        self.assertTrue(self.gui.says("no visible window matches"), self.gui.message())
        self.assertTrue(self.gui.status()["running"])
        self.assertTrue(self.swatches.shows(expected("deutan")))

    def test_a_state_file_in_use(self):
        # Python opens files without sharing them for deletion, as many programs do.
        with open(HOME / "state.json"):
            self.assertEqual(cli("lens-set", "--severity", 44)["state"]["severity"], 44)
            start = time.monotonic()
            win32.click(self.gui.window, VISION["tritan"])
            self.assertLess(time.monotonic() - start, 0.25)  # the window does not freeze meanwhile
        self.assertTrue(win32.wait_for(lambda: self.gui.status()["filter"] == "tritan"))  # caught up later

    def test_command_line_mistakes_show_in_the_gui(self):
        self.gui.tell("--severity", "lots")
        self.assertTrue(self.gui.says("from 0 to 100"), self.gui.message())

    def test_mcp_tools(self):
        client = self.open(McpClient())
        self.assertEqual([x["title"] for x in client.tool("list_windows", filter=SWATCHES)[0]["windows"]], [SWATCHES])
        self.assertEqual(client.tool("snapshot_window", title=SWATCHES, output=str(HOME / "m.png"))[1], ["text", "image"])
        self.assertTrue(client.tool("start_lens", title=SWATCHES, filter="protan", severity=100)[0]["state"]["running"])
        self.assertTrue(self.swatches.shows(expected("protan")))
        self.assertEqual(client.tool("set_lens", severity=40)[0]["state"]["severity"], 40)
        self.assertTrue(self.swatches.shows(expected("protan", 40)))
        self.assertEqual(client.tool("lens_status")[0]["state"]["title"], SWATCHES)
        self.assertFalse(client.tool("stop_lens")[0]["state"]["running"])
        self.assertTrue(client.tool("quit_gui")[0]["ok"])
        self.assertFalse(client.tool("lens_status")[0]["gui_running"])

    def test_the_command_line_starts_the_gui(self):
        self.gui.close()
        state = self.lens("--filter", "deutan")
        self.assertTrue(state["running"])
        self.assertTrue(self.swatches.shows(expected("deutan")))
        self.assertTrue(cli("quit")["ok"])

    # --- layout ---

    def test_layout(self):
        controls = {id: (kind, text, r) for id, kind, text, r in win32.children(self.gui.window)}
        texts = [text for kind, text, _ in controls.values() if kind in ("Button", "Static")]
        keys = [m.group(1).lower() for text in texts if (m := re.search(r"&(\w)", text))]
        self.assertEqual(len(keys), len(set(keys)), sorted(keys))
        groups = {100, 200, 300, 500, 600}
        places = [(id, r) for id, (_, _, r) in controls.items() if id not in groups]
        left, top, right, bottom = win32.bounds(self.gui.window)
        for i, (a, p) in enumerate(places):
            self.assertTrue(left <= p[0] < p[2] <= right and top <= p[1] < p[3] <= bottom, (a, p))
            for b, q in places[i + 1:]:
                self.assertFalse(p[0] < q[2] and q[0] < p[2] and p[1] < q[3] and q[1] < p[3], f"{a} and {b} overlap")

    def test_nothing_moves_when_the_state_changes(self):
        before = [(id, r) for id, _, _, r in win32.children(self.gui.window)]
        self.lens("--filter", "achroma", "--compare")
        self.assertEqual([(id, r) for id, _, _, r in win32.children(self.gui.window)], before)

    def test_smallest_window(self):
        win32.user32.SetWindowPos(self.gui.window, None, 0, 0, 100, 100, win32.SWP_NOMOVE | win32.SWP_NOZORDER | win32.SWP_NOACTIVATE)
        self.test_layout()


if __name__ == "__main__":
    unittest.main()
