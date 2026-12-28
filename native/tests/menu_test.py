"""Presses settings in the app with the real mouse, on Windows with a desktop: choices must open
their menu and take what is picked, and numbers must open a field to type in.

    python menu_test.py <Spacemin.exe>
"""

import ctypes
import subprocess
import sys
import time
from ctypes import wintypes

user = ctypes.WinDLL("user32")
user.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
user.SendMessageW.restype = ctypes.c_ssize_t
user.SendMessageW.argtypes = [wintypes.HWND, wintypes.UINT, ctypes.c_size_t, ctypes.c_ssize_t]
user.GetMenuItemCount.argtypes = [ctypes.c_void_p]
user.GetMenuState.argtypes = [ctypes.c_void_p, wintypes.UINT, wintypes.UINT]
user.GetMenuItemRect.argtypes = [wintypes.HWND, ctypes.c_void_p, wintypes.UINT, ctypes.POINTER(wintypes.RECT)]
Each = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)

# The size in config.h, and where Editor.cpp puts things in it.
WIDTH = 1100
VALUES = 1000
TUNING, MIDI = (878, 33), (960, 67)
SCALE, GLIDE, HEIGHT_PLAYS = 171, 255, 367


def windows(parent=None):
    """Visible windows as (handle, class, title): all at the top, or all inside one."""
    found = []

    def each(window, _):
        if user.IsWindowVisible(window):
            kind, title = ctypes.create_unicode_buffer(99), ctypes.create_unicode_buffer(99)
            user.GetClassNameW(window, kind, 99)
            user.GetWindowTextW(window, title, 99)
            found.append((window, kind.value, title.value))
        return True

    if parent:
        user.EnumChildWindows(parent, Each(each), 0)
    else:
        user.EnumWindows(Each(each), 0)
    return found


def until(what, ask, seconds=10):
    end = time.time() + seconds
    while time.time() < end:
        answer = ask()
        if answer:
            return answer
        time.sleep(0.05)
    raise AssertionError(f"no {what} within {seconds} seconds")


def click(x, y, slip=0):
    user.SetCursorPos(int(x), int(y))
    time.sleep(0.2)
    user.mouse_event(2, 0, 0, 0, 0)
    time.sleep(0.1)
    user.mouse_event(1, slip, 0, 0, 0)
    time.sleep(0.05)
    user.mouse_event(4, 0, 0, 0, 0)
    time.sleep(0.3)


def menu():
    return next((window for window, kind, _ in windows() if kind == "#32768"), None)


def press(view, place, slip=0):
    size, corner = wintypes.RECT(), wintypes.POINT(0, 0)
    user.GetClientRect(view, ctypes.byref(size))
    user.ClientToScreen(view, ctypes.byref(corner))
    scale = size.right / WIDTH
    click(corner.x + place[0] * scale, corner.y + place[1] * scale, slip)


def open_menu(view, name, place):
    """Presses a choice. Returns its menu and the number of the entry that is ticked."""
    # A hand is never quite still: a menu under the mouse would take that for a choice.
    press(view, place, slip=3)
    time.sleep(0.5)  # One that closes by itself has done so now.
    window = menu()
    assert window, f"{name}: no menu opened, or it didn't stay open"
    handle = user.SendMessageW(window, 0x1E1, 0, 0)  # MN_GETHMENU
    count = user.GetMenuItemCount(handle)
    ticked = [i for i in range(count) if user.GetMenuState(handle, i, 0x400) & 8]
    print(f"{name}: a menu of {count}, ticked: {ticked}", flush=True)
    assert count > 1 and len(ticked) == 1
    return handle, ticked[0]


def pick(handle, entry):
    area = wintypes.RECT()
    user.GetMenuItemRect(None, handle, entry, ctypes.byref(area))
    click((area.left + area.right) / 2, (area.top + area.bottom) / 2)
    until("end of the menu", lambda: not menu())


def choose(view, name, place):
    handle, before = open_menu(view, name, place)
    wanted = 0 if before else 1
    pick(handle, wanted)
    handle, after = open_menu(view, name, place)
    assert after == wanted, f"{name}: picked {wanted}, but it is {after}"
    pick(handle, before)


def test(app):
    def our_windows():
        owner = wintypes.DWORD()
        mine = []
        for window in windows():
            user.GetWindowThreadProcessId(window[0], ctypes.byref(owner))
            if owner.value == app.pid:
                mine.append(window)
        return mine

    def view():
        for window, *_ in our_windows():
            for child, _, title in windows(window):
                if title == "IPlug":
                    return window, child
        return None

    window, inside = until("window", view, 30)
    time.sleep(1)
    user.SetForegroundWindow(window)
    user.SetWindowPos(window, None, 0, 0, 0, 0, 1 | 4)
    time.sleep(0.5)
    press(inside, TUNING)
    choose(inside, "Scale", (VALUES, SCALE))

    press(inside, (VALUES, GLIDE))
    until("field to type in", lambda: any(kind.lower() == "edit" for _, kind, _ in windows(inside)))
    print("Glide: a field to type in", flush=True)
    press(inside, TUNING)
    time.sleep(0.5)

    # Where there is no room for the menu below the setting.
    press(inside, MIDI)
    low = user.GetSystemMetrics(1) - 480
    user.SetWindowPos(window, None, 0, low, 0, 0, 1 | 4)
    time.sleep(0.5)
    choose(inside, "Left hand's height, low on the screen", (VALUES, HEIGHT_PLAYS))


# Without sound and MIDI ports: the machine may have no sound card, and the app would ask about it.
program = subprocess.Popen([sys.argv[1], "--no-io"])
try:
    test(program)
    print("Settings open and take what is picked")
except AssertionError as problem:
    print("In front:", windows()[:8])
    sys.exit(f"FAILED: {problem}")
finally:
    program.kill()
