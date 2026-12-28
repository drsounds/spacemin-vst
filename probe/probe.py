import base64, ctypes, io, os, subprocess, sys, threading, time, tempfile
from ctypes import wintypes as w
from PIL import ImageGrab
u = ctypes.windll.user32
u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
root = os.path.abspath(sys.argv[1])
def cls(h):
    b = ctypes.create_unicode_buffer(200); u.GetClassNameW(h, b, 200); return b.value
def windows():
    out = []
    @ctypes.WINFUNCTYPE(ctypes.c_bool, w.HWND, w.LPARAM)
    def each(h, _):
        if u.IsWindowVisible(h):
            r = w.RECT(); u.GetWindowRect(h, ctypes.byref(r))
            b = ctypes.create_unicode_buffer(200); u.GetWindowTextW(h, b, 200)
            out.append((h, cls(h), b.value, (r.left, r.top, r.right, r.bottom)))
        return True
    u.EnumWindows(each, 0); return out
def menus(): return [x[3] for x in windows() if x[1] == '#32768']
def shot(name):
    im = ImageGrab.grab(); im.thumbnail((1000, 1000)); b = io.BytesIO(); im.convert('RGB').save(b, 'JPEG', quality=45)
    print(f'@@PIC {name} ' + base64.b64encode(b.getvalue()).decode())
def move(x, y): u.SetCursorPos(int(x), int(y)); time.sleep(.15)
def down(): u.mouse_event(2, 0, 0, 0, 0)
def up(): u.mouse_event(4, 0, 0, 0, 0)
def click(x, y): move(x, y); down(); time.sleep(.08); up(); time.sleep(.3)
def escape(): u.keybd_event(27, 0, 0, 0); u.keybd_event(27, 0, 2, 0); time.sleep(.3)
def press_menu(name, x, y, hold=.09):
    move(x, y); down(); t0 = time.time(); log = []; upped = False; last = None; pic = False
    while time.time() - t0 < 1.6:
        t = time.time() - t0
        if not upped and t > hold: up(); upped = True; log.append(('UP', round(t, 3)))
        m = menus()
        if m != last: log.append((round(t, 3), m)); last = m
        if t > 1 and not pic: shot(name); pic = True
        time.sleep(.005)
    print('MENU', name, 'at', (x, y), log, '=> OPEN' if menus() else '=> CLOSED', flush=True)
def origin(h):
    p = w.POINT(0, 0); u.ClientToScreen(h, ctypes.byref(p)); return p.x, p.y
def find(c=None, title=None):
    for _ in range(300):
        for x in windows():
            if (c and x[1] == c) or (title and x[2] == title): return x[0]
        time.sleep(.1)
    raise SystemExit(f'no window {c} {title}: {windows()}')
def host(plugin, env):
    p = subprocess.Popen([os.path.join(root, 'host', 'TestHost.exe'), plugin], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=env)
    def read():
        for l in p.stdout:
            if not l.startswith('midi'): print('  host:', l.strip(), flush=True)
    threading.Thread(target=read, daemon=True).start()
    p.stdin.write('open\n'); p.stdin.flush(); return p
def native(name, h):
    time.sleep(4)
    for where, (px, py) in {'top': (20, 20), 'low': (20, u.GetSystemMetrics(1) - 740)}.items():
        u.SetWindowPos(h, 0, px, py, 0, 0, 1 | 4); time.sleep(1); u.SetForegroundWindow(h); time.sleep(.5)
        ox, oy = origin(h)
        for tab, tx, ty, rows in [('tuning', 878, 33, {'scale': 171, 'root': 199}), ('chords', 960, 33, {'scale': 171, 'progression': 227}), ('midi', 960, 67, {'lefthand': 115, 'ports': 171}), ('camera', 1043, 67, {'camera': 115})]:
            click(ox + tx, oy + ty)
            for row, y in rows.items():
                press_menu(f'{name}-{where}-{tab}-{row}', ox + 1000, oy + y)
                if menus(): 
                    m = menus()[0]; click((m[0] + m[2]) / 2, m[1] + 32); print('   after choosing:', menus())
        shot(f'{name}-{where}-end')
def web():
    env = dict(os.environ, SPACEMIN_WEB_DEBUG_PORT='9333', SPACEMIN_WEB_DATA=tempfile.mkdtemp(), SPACEMIN_WEB_SWITCHES='use-fake-device-for-media-stream use-angle=swiftshader enable-unsafe-swiftshader')
    p = host(os.path.join(root, 'web', 'SpaceminWeb.vst3'), env); h = find('TestHost')
    from playwright.sync_api import sync_playwright
    with sync_playwright() as pw:
        for _ in range(100):
            try: b = pw.chromium.connect_over_cdp('http://127.0.0.1:9333'); break
            except Exception: time.sleep(.5)
        page = None
        while not page:
            page = next((q for c in b.contexts for q in c.pages if 'spacemin' in q.url), None); time.sleep(.2)
        page.on('pageerror', lambda e: print('PAGEERROR', e)); page.on('console', lambda m: print('CONSOLE', m.type, m.text) if m.type == 'error' else None)
        page.get_by_role('button', name='Play by touch').wait_for(); time.sleep(2)
        ox, oy = origin(h)
        def press(loc):
            loc.scroll_into_view_if_needed(); time.sleep(.4); r = loc.bounding_box(); click(ox + r['x'] + r['width'] / 2, oy + r['y'] + r['height'] / 2); time.sleep(.6)
        press(page.get_by_role('button', name='Play by touch')); time.sleep(1)
        press(page.get_by_role('button', name='Settings', exact=True)); shot('web-settings')
        rows = page.locator('button[data-srow]:visible'); sheet = page.locator('.fixed [role=dialog][aria-label]')
        done = 0
        for group in ['CAMERA & HANDS', 'TUNING', 'CHORDS']:
            press(page.get_by_text(group, exact=False).first)
            n = rows.count(); print(group, n, flush=True)
            for i in range(n):
                row = rows.nth(i); t = row.inner_text().replace('\n', ' '); press(row); radios = page.locator('[role=radio]:visible').count()
                sliders = page.locator('.z-\\[65\\] input[type=range]').count()
                print('ROW', t, '| choices', radios, 'sliders', sliders, flush=True)
                if radios > 1:
                    if done < 2: shot(f'web-choice{done}')
                    done += 1
                    press(page.locator('[role=radio]:visible').nth(1)); print('   chosen; choices left', page.locator('[role=radio]:visible').count(), 'now', rows.nth(i).inner_text().replace('\n', ' '), flush=True)
                else: escape()
                if done >= 4 * (['CAMERA & HANDS', 'TUNING', 'CHORDS'].index(group) + 1): break
            shot('web-' + group[:4]); page.get_by_role('button', name='Settings', exact=False).all_inner_texts()
            for q in page.get_by_role('button').all():
                l = q.get_attribute('aria-label')
                if q.is_visible() and l and 'back' in l.lower(): press(q); break
            else: print('no back button', [q.get_attribute('aria-label') for q in page.get_by_role('button').all()][:20])
        print('native selects in page:', page.locator('select').count())
    p.kill()
print('screen', u.GetSystemMetrics(0), u.GetSystemMetrics(1))
env = dict(os.environ, GALLIUM_DRIVER='llvmpipe')
def step(f):
    try: f()
    except BaseException as e: print('FAILED', repr(e)); shot('failed')
def a():
    p = host(os.path.join(root, 'native', 'Spacemin.vst3'), env); h = find('TestHost'); native('vst3', h); p.kill()
def c():
    p = subprocess.Popen([os.path.join(root, 'native', 'Spacemin.exe')], env=env); time.sleep(6); print(windows())
    h = next(x[0] for x in windows() if 'Spacemin' in x[2]); native('app', h); p.kill()
step(web)
