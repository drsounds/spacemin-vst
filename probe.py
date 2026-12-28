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
print('scale', rect(v), rect(win))
user.SetWindowPos(win, None, 0, H - 480, 0, 0, 5); time.sleep(.4); q = rect(v); print('low: view', q, 'row at', q[1] + 367 * (q[2] - q[0]) / WIDTH, 'window', rect(win))
for room, jitter in ((70, 0), (70, 1), (70, 3), (55, 1), (55, 3), (150, 3)):
    c = wintypes.POINT(0, 0); user.ClientToScreen(v, ctypes.byref(c)); s = wintypes.RECT(); user.GetClientRect(v, ctypes.byref(s)); k = s.right / WIDTH
    top = rect(win)[1]; want = H - room - 128 * k
    user.SetWindowPos(win, None, 0, int(top + want - c.y), 0, 0, 5); time.sleep(.4); c = wintypes.POINT(0, 0); user.ClientToScreen(v, ctypes.byref(c))
    y = int(c.y + 115 * k); user.SetCursorPos(int(c.x + 1000 * k), y); time.sleep(.2)
    user.mouse_event(2, 0, 0, 0, 0); time.sleep(.15); a = menu(); a = a and rect(a)
    if jitter: user.mouse_event(1, jitter, 0, 0, 0); time.sleep(.05)
    user.mouse_event(4, 0, 0, 0, 0); time.sleep(.5); b = menu()
    print('room', room, 'jitter', jitter, 'mouse', y, 'while pressed', a, 'after letting go', 'open' if b else 'CLOSED', flush=True)
    if b: user.keybd_event(27, 0, 0, 0); user.keybd_event(27, 0, 2, 0); time.sleep(.4)
app.kill()
