# -*- coding: utf-8 -*-
import ctypes, time
from ctypes import wintypes
user32 = ctypes.windll.user32
kernel32 = ctypes.windll.kernel32
COMMAND = 'py "D:/UrealEngie/gameBaseFatapro/Scripts/restore_all_manual_models.py"'
TARGET_PID = int(open(r"D:\UrealEngie\gameBaseFatapro\Saved\ue_pid.txt", encoding="utf-8").read().strip())
EnumWindowsProc = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
found = []

def _enum(hwnd, _lparam):
    class_name = ctypes.create_unicode_buffer(256)
    user32.GetClassNameW(hwnd, class_name, 256)
    if class_name.value != "UnrealWindow":
        return True
    length = user32.GetWindowTextLengthW(hwnd)
    if length <= 0:
        return True
    title = ctypes.create_unicode_buffer(length + 1)
    user32.GetWindowTextW(hwnd, title, length + 1)
    pid = wintypes.DWORD()
    user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
    if pid.value == TARGET_PID and ("gameBase" in title.value or "虚幻" in title.value or "Unreal" in title.value):
        found.append((hwnd, title.value))
    return True

user32.EnumWindows(EnumWindowsProc(_enum), 0)
if not found:
    raise SystemExit("no target window")
hwnd, title = found[-1]
print("using", hwnd, title)
data = COMMAND.encode("utf-16-le") + b"\x00\x00"
kernel32.GlobalAlloc.restype = ctypes.c_void_p
kernel32.GlobalAlloc.argtypes = [wintypes.UINT, ctypes.c_size_t]
kernel32.GlobalLock.restype = ctypes.c_void_p
kernel32.GlobalLock.argtypes = [ctypes.c_void_p]
mem = kernel32.GlobalAlloc(0x0002, len(data))
locked = kernel32.GlobalLock(mem)
ctypes.memmove(locked, data, len(data))
kernel32.GlobalUnlock(mem)
for _ in range(30):
    if user32.OpenClipboard(None):
        break
    time.sleep(0.05)
else:
    raise SystemExit("clipboard")
user32.EmptyClipboard()
user32.SetClipboardData(13, mem)
user32.CloseClipboard()

user32.AllowSetForegroundWindow(0xFFFFFFFF)
user32.ShowWindow(hwnd, 9)
for i in range(15):
    fg = user32.GetForegroundWindow()
    ft = user32.GetWindowThreadProcessId(fg, None)
    tt = user32.GetWindowThreadProcessId(hwnd, None)
    this = kernel32.GetCurrentThreadId()
    if ft:
        user32.AttachThreadInput(ft, this, True)
    if tt and tt != this:
        user32.AttachThreadInput(tt, this, True)
    user32.keybd_event(0x12, 0, 0, 0)
    user32.SetForegroundWindow(hwnd)
    user32.BringWindowToTop(hwnd)
    user32.keybd_event(0x12, 0, 0x0002, 0)
    if ft:
        user32.AttachThreadInput(ft, this, False)
    if tt and tt != this:
        user32.AttachThreadInput(tt, this, False)
    time.sleep(0.2)
    if user32.GetForegroundWindow() == hwnd:
        break
print("foreground", user32.GetForegroundWindow(), "target", hwnd)

def tap(vk, scan=0):
    user32.keybd_event(vk, scan, 0, 0)
    time.sleep(0.05)
    user32.keybd_event(vk, scan, 0x0002, 0)
    time.sleep(0.05)

# Even if focus imperfect, try send
time.sleep(0.3)
tap(0x1B); time.sleep(0.2); tap(0x1B); time.sleep(0.3)
tap(0xC0, 0x29); time.sleep(0.8)
user32.keybd_event(0x11, 0, 0, 0); tap(0x41); user32.keybd_event(0x11, 0, 0x0002, 0)
time.sleep(0.05); tap(0x08); time.sleep(0.05)
user32.keybd_event(0x11, 0, 0, 0); tap(0x56); user32.keybd_event(0x11, 0, 0x0002, 0)
time.sleep(0.15); tap(0x0D)
print("sent", COMMAND)
