"""The few Windows functions that the desktop tests need. Windows are driven by messages: the mouse, the keyboard and
the focus of the person at the screen are left alone."""
import ctypes
import ctypes.wintypes as w
import time

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32")
dwmapi = ctypes.WinDLL("dwmapi")
user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))

LRESULT = ctypes.c_ssize_t
WNDPROC = ctypes.WINFUNCTYPE(LRESULT, w.HWND, w.UINT, w.WPARAM, w.LPARAM)
for library, name, result, arguments in (
        (user32, "SendMessageW", LRESULT, (w.HWND, w.UINT, w.WPARAM, w.LPARAM)),
        (user32, "PostMessageW", w.BOOL, (w.HWND, w.UINT, w.WPARAM, w.LPARAM)),
        (user32, "DefWindowProcW", LRESULT, (w.HWND, w.UINT, w.WPARAM, w.LPARAM)),
        (user32, "FindWindowW", w.HWND, (w.LPCWSTR, w.LPCWSTR)),
        (user32, "GetDlgItem", w.HWND, (w.HWND, ctypes.c_int)),
        (user32, "GetWindow", w.HWND, (w.HWND, w.UINT)),
        (user32, "GetWindowRect", w.BOOL, (w.HWND, w.LPRECT)),
        (user32, "GetClassNameW", ctypes.c_int, (w.HWND, w.LPWSTR, ctypes.c_int)),
        (user32, "GetWindowTextW", ctypes.c_int, (w.HWND, w.LPWSTR, ctypes.c_int)),
        (user32, "GetWindowLongW", w.LONG, (w.HWND, ctypes.c_int)),
        (user32, "GetWindowThreadProcessId", w.DWORD, (w.HWND, w.LPVOID)),
        (user32, "GetGUIThreadInfo", w.BOOL, (w.DWORD, w.LPVOID)),
        (user32, "IsWindowEnabled", w.BOOL, (w.HWND,)),
        (user32, "SetWindowPos", w.BOOL, (w.HWND, w.HWND, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, w.UINT)),
        (user32, "GetDC", w.HDC, (w.HWND,)),
        (user32, "ReleaseDC", ctypes.c_int, (w.HWND, w.HDC)),
        (user32, "CreateWindowExW", w.HWND, (w.DWORD, w.LPCWSTR, w.LPCWSTR, w.DWORD, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                                            ctypes.c_int, w.HWND, w.HMENU, w.HINSTANCE, w.LPVOID)),
        (user32, "BeginPaint", w.HDC, (w.HWND, w.LPVOID)),
        (user32, "EndPaint", w.BOOL, (w.HWND, w.LPVOID)),
        (user32, "FillRect", ctypes.c_int, (w.HDC, w.LPRECT, w.HBRUSH)),
        (gdi32, "CreateSolidBrush", w.HBRUSH, (w.COLORREF,)),
        (gdi32, "GetPixel", w.COLORREF, (w.HDC, ctypes.c_int, ctypes.c_int)),
        (gdi32, "DeleteObject", w.BOOL, (w.HGDIOBJ,)),
        (dwmapi, "DwmGetWindowAttribute", LRESULT, (w.HWND, w.DWORD, w.LPVOID, w.DWORD))):
    function = getattr(library, name)
    function.restype, function.argtypes = result, arguments

WM_CLOSE, WM_GETTEXT, WM_KEYDOWN, VK_TAB = 0x10, 0x0D, 0x100, 9
BM_GETCHECK, BM_CLICK, TBM_SETPOSNOTIFY = 0xF0, 0xF5, 0x422
LVM_GETITEMCOUNT, LVM_GETNEXTITEM, LVNI_SELECTED = 0x1004, 0x100C, 2
HKM_SETHOTKEY, EN_CHANGE = 0x401, 0x300
SWP_NOMOVE, SWP_NOZORDER, SWP_NOACTIVATE = 2, 4, 0x10


def wait_for(condition, seconds=5):
    """Repeats until the condition gives something true, and returns that; the last value after the time is over."""
    end = time.monotonic() + seconds
    while not (value := condition()) and time.monotonic() < end:
        time.sleep(0.03)
    return value


def title(window):
    text = ctypes.create_unicode_buffer(512)
    user32.GetWindowTextW(window, text, 512)
    return text.value


def control_text(window, control):
    text = ctypes.create_unicode_buffer(2048)
    user32.SendMessageW(user32.GetDlgItem(window, control), WM_GETTEXT, 2048, ctypes.addressof(text))
    return text.value


def send(window, control, message, wparam=0, lparam=0):
    return user32.SendMessageW(user32.GetDlgItem(window, control), message, wparam, lparam)


def click(window, control):
    send(window, control, BM_CLICK)


class ThreadInfo(ctypes.Structure):
    _fields_ = [("size", w.DWORD), ("flags", w.DWORD), ("active", w.HWND), ("focus", w.HWND), ("capture", w.HWND),
                ("menu_owner", w.HWND), ("move_size", w.HWND), ("caret", w.HWND), ("caret_place", w.RECT)]


def focused(window):
    """The id of the control that has the focus within the program of this window, whatever the person is using."""
    info = ThreadInfo(size=ctypes.sizeof(ThreadInfo))
    user32.GetGUIThreadInfo(user32.GetWindowThreadProcessId(window, None), ctypes.byref(info))
    return user32.GetWindowLongW(info.focus, -12) if info.focus else None


def checked(window, control):
    return send(window, control, BM_GETCHECK) == 1


def enabled(window, control):
    return bool(user32.IsWindowEnabled(user32.GetDlgItem(window, control)))


def bounds(window):
    r = w.RECT()
    user32.GetWindowRect(window, ctypes.byref(r))
    return r.left, r.top, r.right, r.bottom


def visible_bounds(window):
    r = w.RECT()
    dwmapi.DwmGetWindowAttribute(window, 9, ctypes.byref(r), ctypes.sizeof(r))
    return r.left, r.top, r.right, r.bottom


def children(window):
    """(id, class, text, bounds) of the controls, in the order of the Tab key."""
    found, child = [], user32.GetWindow(window, 5)
    while child:
        name = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(child, name, 64)
        found.append((user32.GetWindowLongW(child, -12), name.value, title(child), bounds(child)))
        child = user32.GetWindow(child, 2)
    return found


def screen_colors(points):
    dc = user32.GetDC(None)
    values = [gdi32.GetPixel(dc, x, y) for x, y in points]
    user32.ReleaseDC(None, dc)
    return [(v & 255, v >> 8 & 255, v >> 16 & 255) for v in values]
