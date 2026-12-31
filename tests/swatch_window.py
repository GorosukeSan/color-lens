"""A small window with six colors, for the desktop tests: swatch_window.py <title> <x> <y> [topmost]

It opens without taking the focus, prints its handle and ends when it is closed.
"""
import ctypes
import ctypes.wintypes as w
import sys

from win32 import WNDPROC, gdi32, user32

COLORS = [(255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0), (255, 0, 255), (0, 255, 255)]
WIDTH, HEIGHT = 480, 240


class WindowClass(ctypes.Structure):
    _fields_ = [("style", w.UINT), ("procedure", WNDPROC), ("class_extra", ctypes.c_int), ("window_extra", ctypes.c_int),
                ("instance", w.HINSTANCE), ("icon", w.HICON), ("cursor", w.HANDLE), ("background", w.HBRUSH),
                ("menu", w.LPCWSTR), ("name", w.LPCWSTR)]


@WNDPROC
def procedure(window, message, wparam, lparam):
    if message == 0x0F:  # WM_PAINT
        paint, client = ctypes.create_string_buffer(72), w.RECT()
        dc = user32.BeginPaint(window, paint)
        user32.GetClientRect(window, ctypes.byref(client))
        for i, (r, g, b) in enumerate(COLORS):
            brush = gdi32.CreateSolidBrush(r | g << 8 | b << 16)
            strip = w.RECT(client.right * i // 6, 0, client.right * (i + 1) // 6, client.bottom)
            user32.FillRect(dc, ctypes.byref(strip), brush)
            gdi32.DeleteObject(brush)
        user32.EndPaint(window, paint)
        return 0
    if message == 0x02:  # WM_DESTROY
        user32.PostQuitMessage(0)
        return 0
    return user32.DefWindowProcW(window, message, wparam, lparam)


def main():
    name, x, y = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    topmost = 0x8 if "topmost" in sys.argv[4:] else 0
    user32.RegisterClassW(ctypes.byref(WindowClass(style=3, procedure=procedure, name="ColorLensTestSwatches")))
    window = user32.CreateWindowExW(0x08000000 | topmost, "ColorLensTestSwatches", name, 0x00CF0000, x, y, WIDTH, HEIGHT,
                                    None, None, None, None)  # WS_EX_NOACTIVATE, WS_OVERLAPPEDWINDOW
    user32.ShowWindow(window, 4)  # SW_SHOWNOACTIVATE
    print(window, flush=True)
    message = w.MSG()
    while user32.GetMessageW(ctypes.byref(message), None, 0, 0) > 0:
        user32.DispatchMessageW(ctypes.byref(message))


if __name__ == "__main__":
    main()
