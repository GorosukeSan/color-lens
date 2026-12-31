"""Test windows and the GUI, started and stopped by the desktop tests."""
import re
import subprocess
import sys

import win32
from support import ENVIRONMENT, GUI, HOME, ROOT, cli
from swatch_window import COLORS  # noqa: F401  used by the tests

MARK = "Color Lens test"  # in the title of every test window; the GUI is told to list only these
INI = HOME / "settings.ini"
STATUS_BAR = 700


class Swatches:
    def __init__(self, title=f"{MARK} - Swatches", x=60, y=60, *flags):
        self.process = subprocess.Popen([sys.executable, ROOT / "tests" / "swatch_window.py", title, str(x), str(y), *flags],
                                        stdout=subprocess.PIPE)
        self.window = int(self.process.stdout.readline())

    def colors(self):
        """What the screen shows in the middle of each strip."""
        left, top, right, bottom = win32.visible_bounds(self.window)
        return win32.screen_colors([(left + (right - left) * (2 * i + 1) // 12, bottom - (bottom - top) // 4) for i in range(6)])

    def shows(self, wanted, tolerance=2):
        def matches():
            return all(abs(a - b) <= tolerance for got, want in zip(self.colors(), wanted) for a, b in zip(got, want))
        return bool(win32.wait_for(matches))

    def close(self):
        win32.user32.PostMessageW(self.window, win32.WM_CLOSE, 0, 0)
        self.process.wait(10)
        self.process.stdout.close()


class Gui:
    def __init__(self, *arguments, compatibility=None):
        environment = dict(ENVIRONMENT, **({"__COMPAT_LAYER": compatibility} if compatibility else {}))
        show = subprocess.STARTUPINFO(dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=4)  # not activated
        self.process = subprocess.Popen([GUI, "--only", MARK, *arguments], env=environment, startupinfo=show)
        self.window = win32.wait_for(lambda: self.status() and int(self.status()["gui_hwnd"], 16))
        assert self.window, "the GUI did not start"

    @staticmethod
    def status():
        return cli("status").get("state")

    def tell(self, *arguments):
        """Hands a command line to the running GUI, as a second start does."""
        subprocess.run([GUI, *map(str, arguments)], env=ENVIRONMENT, timeout=20, check=True)

    def message(self):
        return win32.control_text(self.window, STATUS_BAR)

    def says(self, text):
        return bool(win32.wait_for(lambda: text in self.message()))

    def close(self):
        if self.process.poll() is None:
            win32.user32.PostMessageW(self.window, win32.WM_CLOSE, 0, 0)
        self.process.wait(10)


def setting(key):
    try:
        text = INI.read_text(encoding="mbcs")
    except OSError:  # missing, or being written
        return None
    found = re.search(rf"^{key}=(\d+)", text, re.M)
    return found and int(found.group(1))
