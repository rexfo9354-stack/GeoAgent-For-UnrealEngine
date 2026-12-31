# -*- coding: utf-8 -*-
import ctypes, time
from ctypes import wintypes
user32 = ctypes.windll.user32
kernel32 = ctypes.windll.kernel32
COMMAND = 'py "D:/UrealEngie/gameBaseFatapro/Scripts/restore_all_manual_models.py"'
EnumWindowsProc = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
found = []

def _enum(hwnd, _lparam):
    buf = ctypes.create_unicode_buffer(256)
    user32.GetClassNameW(hwnd, buf, 256)
    if buf.value != "UnrealWindow":
        return True
    n = user32.GetWindowTextLengthW(hwnd)
    if n <= 0:
        return True
    title = ctypes.create_unicode_buffer(n + 1)
    user32.GetWindowTextW(hwnd, title, n + 1)
    pid = wintypes.DWORD()
    user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
    if "gameBase" in title.value or "虚幻编辑器" in title.value:
        found.append((hwnd, pid.value, title.value))
    return True

user32.EnumWindows(EnumWindowsProc(_enum), 0)
if not found:
    raise SystemExit("no window")
found.sort(key=lambda x: x[1])
hwnd, pid, title = found[-1]
print("using", hwnd, pid, title)

data = COMMAND.encode("utf-16-le") + b"\x00\x00"
GMEM_MOVEABLE = 0x0002
kernel32.GlobalAlloc.restype = ctypes.c_void_p
kernel32.GlobalAlloc.argtypes = [wintypes.UINT, ctypes.c_size_t]
kernel32.GlobalLock.restype = ctypes.c_void_p
kernel32.GlobalLock.argtypes = [ctypes.c_void_p]
kernel32.GlobalUnlock.argtypes = [ctypes.c_void_p]
hmem = kernel32.GlobalAlloc(GMEM_MOVEABLE, len(data))
ptr = kernel32.GlobalLock(hmem)
ctypes.memmove(ptr, data, len(data))
kernel32.GlobalUnlock(ctypes.c_void_p(hmem))
for _ in range(40):
    if user32.OpenClipboard(None):
        break
    time.sleep(0.05)
else:
    raise SystemExit("clipboard")
user32.EmptyClipboard()
user32.SetClipboardData(13, hmem)
user32.CloseClipboard()

HWND_TOPMOST = -1
HWND_NOTOPMOST = -2
SWP_NOMOVE = 0x0002
SWP_NOSIZE = 0x0001
user32.AllowSetForegroundWindow(0xFFFFFFFF)
user32.ShowWindow(hwnd, 9)
user32.SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE)
user32.BringWindowToTop(hwnd)
user32.SetForegroundWindow(hwnd)
time.sleep(0.4)
user32.SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE)
print("fg", user32.GetForegroundWindow(), "target", hwnd)

def tap(vk, scan=0):
    user32.keybd_event(vk, scan, 0, 0)
    time.sleep(0.05)
    user32.keybd_event(vk, scan, 0x0002, 0)
    time.sleep(0.05)

time.sleep(0.3)
tap(0x1B); time.sleep(0.25); tap(0x1B); time.sleep(0.35)
tap(0xC0, 0x29); time.sleep(0.8)
user32.keybd_event(0x11, 0, 0, 0); tap(0x41); user32.keybd_event(0x11, 0, 0x0002, 0)
time.sleep(0.05); tap(0x08); time.sleep(0.08)
user32.keybd_event(0x11, 0, 0, 0); tap(0x56); user32.keybd_event(0x11, 0, 0x0002, 0)
time.sleep(0.15); tap(0x0D)
print("sent", COMMAND)
