import sys, time, subprocess
src = open('native/tests/menu_test.py').read().split('program = subprocess')[0]
exec(src)
def rect(w):
    r = wintypes.RECT(); user.GetWindowRect(w, ctypes.byref(r)); return (r.left, r.top, r.right, r.bottom)
app = subprocess.Popen([sys.argv[1], '--no-io'])
def view():
    for w, *_ in windows():
        o = wintypes.DWORD(); user.GetWindowThreadProcessId(w, ctypes.byref(o))
        if o.value == app.pid:
            for c, _, t in windows(w):
                if t == 'IPlug': return w, c
win, v = until('window', view, 30); time.sleep(1); user.SetForegroundWindow(win); press(v, MIDI)
H = user.GetSystemMetrics(1); print('screen', H)
for room in (150, 70, 40, 25, 10):
    c = wintypes.POINT(0, 0); user.ClientToScreen(v, ctypes.byref(c)); s = wintypes.RECT(); user.GetClientRect(v, ctypes.byref(s)); k = s.right / WIDTH
    top = rect(win)[1]; want = H - room - 128 * k
    user.SetWindowPos(win, None, 0, int(top + want - c.y), 0, 0, 5); time.sleep(.4); c = wintypes.POINT(0, 0); user.ClientToScreen(v, ctypes.byref(c))
    y = int(c.y + 115 * k); user.SetCursorPos(int(c.x + 1000 * k), y); time.sleep(.2)
    user.mouse_event(2, 0, 0, 0, 0); time.sleep(.15); a = menu(); a = a and rect(a)
    user.mouse_event(4, 0, 0, 0, 0); time.sleep(.5); b = menu()
    print('room', room, 'mouse', y, 'while pressed', a, 'after letting go', 'open' if b else 'CLOSED', flush=True)
    if b: user.keybd_event(27, 0, 0, 0); user.keybd_event(27, 0, 2, 0); time.sleep(.4)
app.kill()
