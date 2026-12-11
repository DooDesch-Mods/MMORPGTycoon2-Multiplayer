"""Capture and size lab game windows without focus or the OS cursor (Windows only).

capture(pid) returns the client area as a PIL image through PrintWindow, which also
works for covered or background windows. resize(pid, width, height, borderless)
sets the client area, for example to 1920x1080 for store captures.
"""
import ctypes
import sys
from ctypes import wintypes

user32 = ctypes.WinDLL('user32', use_last_error=True)
gdi32 = ctypes.WinDLL('gdi32', use_last_error=True)
user32.GetWindowLongPtrW.restype = ctypes.c_ssize_t
user32.SetWindowLongPtrW.restype = ctypes.c_ssize_t
user32.SetWindowLongPtrW.argtypes = [wintypes.HWND, ctypes.c_int, ctypes.c_ssize_t]
PW_CLIENTONLY, PW_RENDERFULLCONTENT = 1, 2
GWL_STYLE = -16
FRAME = 0x00C00000 | 0x00040000 | 0x00080000 | 0x00020000 | 0x00010000
SWP_NOZORDER, SWP_NOACTIVATE, SWP_FRAMECHANGED = 0x0004, 0x0010, 0x0020


class WindowError(RuntimeError):
    pass


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [('biSize', wintypes.DWORD), ('biWidth', ctypes.c_long), ('biHeight', ctypes.c_long),
                ('biPlanes', wintypes.WORD), ('biBitCount', wintypes.WORD), ('biCompression', wintypes.DWORD),
                ('biSizeImage', wintypes.DWORD), ('biXPelsPerMeter', ctypes.c_long), ('biYPelsPerMeter', ctypes.c_long),
                ('biClrUsed', wintypes.DWORD), ('biClrImportant', wintypes.DWORD)]


def find_window(pid):
    found = []
    callback_type = ctypes.WINFUNCTYPE(ctypes.c_bool, wintypes.HWND, wintypes.LPARAM)

    def callback(hwnd, _):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    user32.EnumWindows(callback_type(callback), 0)
    if not found:
        raise WindowError(f'no visible window for pid {pid}')
    return found[0]


def client_size(hwnd):
    rect = wintypes.RECT()
    if not user32.GetClientRect(hwnd, ctypes.byref(rect)):
        raise WindowError(f'GetClientRect failed error={ctypes.get_last_error()}')
    return rect.right, rect.bottom


def capture(pid):
    from PIL import Image
    hwnd = find_window(pid)
    width, height = client_size(hwnd)
    window_dc = user32.GetDC(hwnd)
    memory_dc = gdi32.CreateCompatibleDC(window_dc)
    bitmap = gdi32.CreateCompatibleBitmap(window_dc, width, height)
    try:
        gdi32.SelectObject(memory_dc, bitmap)
        if not user32.PrintWindow(hwnd, memory_dc, PW_CLIENTONLY | PW_RENDERFULLCONTENT):
            raise WindowError(f'PrintWindow failed error={ctypes.get_last_error()}')
        header = BITMAPINFOHEADER(ctypes.sizeof(BITMAPINFOHEADER), width, -height, 1, 32, 0, 0, 0, 0, 0, 0)
        buffer = ctypes.create_string_buffer(width * height * 4)
        if gdi32.GetDIBits(memory_dc, bitmap, 0, height, buffer, ctypes.byref(header), 0) != height:
            raise WindowError('GetDIBits returned fewer rows than the client area')
    finally:
        gdi32.DeleteObject(bitmap)
        gdi32.DeleteDC(memory_dc)
        user32.ReleaseDC(hwnd, window_dc)
    return Image.frombuffer('RGBA', (width, height), buffer, 'raw', 'BGRA', 0, 1).convert('RGB')


def resize(pid, width, height, borderless):
    hwnd = find_window(pid)
    style = user32.GetWindowLongPtrW(hwnd, GWL_STYLE)
    style = style & ~FRAME if borderless else style | FRAME
    user32.SetWindowLongPtrW(hwnd, GWL_STYLE, style)
    rect = wintypes.RECT(0, 0, width, height)
    if not borderless:
        user32.AdjustWindowRect(ctypes.byref(rect), wintypes.DWORD(style & 0xFFFFFFFF), False)
    origin = 0 if borderless else 40
    if not user32.SetWindowPos(hwnd, None, origin, origin, rect.right - rect.left, rect.bottom - rect.top,
                               SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED):
        raise WindowError(f'SetWindowPos failed error={ctypes.get_last_error()}')
    actual = client_size(hwnd)
    if actual != (width, height):
        raise WindowError(f'client area is {actual[0]}x{actual[1]}, required {width}x{height}')
    return actual


if __name__ == '__main__':
    if len(sys.argv) == 3:
        image = capture(int(sys.argv[1]))
        image.save(sys.argv[2])
        print(sys.argv[2], image.width, image.height)
    elif len(sys.argv) == 5:
        print(resize(int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3]), sys.argv[4] == 'borderless'))
    else:
        raise SystemExit('usage: window_capture.py <pid> <out.png> | <pid> <width> <height> borderless|framed')
