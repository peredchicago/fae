"""Containers against the real engine: py -3.12 tests/ui/containers_e2e.py <app folder> <screenshot folder>
<app folder> holds a preview build (portable: its profile is beside fae.exe) and is WIPED of its profile files.
Three tabs on the same site (no container, container 1, container 2), a cookie and a localStorage value in each, popups
and links, a restart with session restore. No mouse or keyboard input: DevTools on a local port and posted messages to
this run's own window. Only the process this script starts is ever closed."""
import base64, ctypes, json, os, shutil, socket, struct, subprocess, sys, time, urllib.request
from ctypes import wintypes as W
from pathlib import Path

APP = Path(sys.argv[1]).resolve(); OUT = Path(sys.argv[2]).resolve(); SITE = 'https://www.twitch.tv/'
PORT = 9333; NAMES = ['default', 'jar1', 'jar2']
u = ctypes.windll.user32
u.PostMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
failed = []


def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what, flush=True)
    if not ok: failed.append(what)


def windows(pid):
    out = []
    @ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
    def each(h, _):
        p = W.DWORD(); u.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid and u.IsWindowVisible(h):
            c = ctypes.create_unicode_buffer(200); u.GetClassNameW(h, c, 200); r = W.RECT(); u.GetWindowRect(h, ctypes.byref(r))
            out.append((h, c.value, (r.right - r.left) * (r.bottom - r.top)))
        return True
    u.EnumWindows(each, 0); return sorted(out, key=lambda x: -x[2])


class CDP:
    """A minimal DevTools websocket client (standard library only)."""
    def __init__(self, url):
        host, path = url[5:].split('/', 1); h, p = host.split(':')
        self.s = socket.create_connection((h, int(p)), timeout=60); key = base64.b64encode(os.urandom(16)).decode()
        self.s.sendall(f'GET /{path} HTTP/1.1\r\nHost: {host}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n'.encode())
        head = b''
        while b'\r\n\r\n' not in head: head += self.s.recv(1)
        assert b'101' in head.split(b'\r\n')[0], head; self.n = 0

    def _read(self, n):
        b = b''
        while len(b) < n:
            c = self.s.recv(n - len(b)); assert c, 'socket closed'; b += c
        return b

    def call(self, method, session=None, **params):
        self.n += 1; msg = {'id': self.n, 'method': method, 'params': params}
        if session: msg['sessionId'] = session
        data = json.dumps(msg).encode(); mask = os.urandom(4)
        size = len(data); head = bytes([0x81]) + (bytes([0x80 | size]) if size < 126 else bytes([0xFE]) + struct.pack('>H', size) if size < 65536 else bytes([0xFF]) + struct.pack('>Q', size))
        self.s.sendall(head + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(data)))
        text = b''
        while True:
            a, b = self._read(2); n = b & 127
            if n == 126: n = struct.unpack('>H', self._read(2))[0]
            elif n == 127: n = struct.unpack('>Q', self._read(8))[0]
            text += self._read(n)
            if not a & 0x80: continue
            reply = json.loads(text); text = b''
            if reply.get('id') == self.n:
                assert 'error' not in reply, (method, reply['error']); return reply['result']


class Fae:
    def __init__(self):
        env = dict(os.environ, WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS=f'--remote-debugging-port={PORT}', BROWSER_NO_ONBOARDING='1')
        self.p = subprocess.Popen([str(APP / 'fae.exe')], cwd=APP, env=env)
        print('started fae.exe pid', self.p.pid, flush=True)
        self.cdp = None; self.sessions = {}
        for _ in range(120):
            try:
                info = json.load(urllib.request.urlopen(f'http://127.0.0.1:{PORT}/json/version', timeout=2))
                self.cdp = CDP(info['webSocketDebuggerUrl']); break
            except OSError: time.sleep(.5)
        assert self.cdp, 'no DevTools endpoint'
        self.window = None
        for _ in range(60):
            w = windows(self.p.pid)
            if w: self.window = w[0][0]; break
            time.sleep(.5)
        assert self.window, 'no window'

    def pages(self):
        return [t for t in self.cdp.call('Target.getTargets')['targetInfos'] if t['type'] == 'page' and 'twitch.tv' in t['url']]

    def js(self, target, expression, gesture=False):
        if target not in self.sessions: self.sessions[target] = self.cdp.call('Target.attachToTarget', targetId=target, flatten=True)['sessionId']
        return self.cdp.call('Runtime.evaluate', self.sessions[target], expression=expression, returnByValue=True, userGesture=gesture)['result'].get('value')

    def wait_pages(self, n, seconds=90):
        end = time.time() + seconds
        while time.time() < end:
            p = self.pages()
            if len(p) >= n and all(self.js(t['targetId'], 'document.readyState') == 'complete' for t in p): return p
            time.sleep(1)
        raise AssertionError(f'{len(self.pages())} twitch pages, wanted {n}')

    def shortcut(self, command):   # main.cpp: Shortcut = WM_APP+1, SelectTabBase = 3010
        u.PostMessageW(self.window, 0x8001, command, 0); time.sleep(2)

    def by_tab(self, count=3):
        """The page shown by each of the first `count` tabs, in tab order."""
        found = []
        for i in range(count):
            self.shortcut(3010 + i)
            shown = []
            for _ in range(90):   # a restored tab loads when first shown
                shown = [t for t in self.pages() if self.js(t['targetId'], 'document.visibilityState') == 'visible']
                if len(shown) == 1 and self.js(shown[0]['targetId'], 'document.readyState') == 'complete': break
                time.sleep(1)
            assert len(shown) == 1, f'tab {i}: {len(shown)} visible pages'
            found.append(shown[0])
        return found

    def shot(self, name):
        """PrintWindow of this run's own window, saved as BMP."""
        g = ctypes.windll.gdi32; r = W.RECT(); u.GetWindowRect(self.window, ctypes.byref(r)); w, h = r.right - r.left, r.bottom - r.top
        u.GetDC.restype = W.HDC; g.CreateCompatibleDC.restype = W.HDC; g.CreateCompatibleBitmap.restype = W.HBITMAP
        g.CreateCompatibleDC.argtypes = [W.HDC]; g.CreateCompatibleBitmap.argtypes = [W.HDC, ctypes.c_int, ctypes.c_int]; g.SelectObject.argtypes = [W.HDC, W.HANDLE]
        u.PrintWindow.argtypes = [W.HWND, W.HDC, W.UINT]; g.GetDIBits.argtypes = [W.HDC, W.HBITMAP, W.UINT, W.UINT, ctypes.c_void_p, ctypes.c_void_p, W.UINT]
        screen = u.GetDC(None); dc = g.CreateCompatibleDC(screen); bmp = g.CreateCompatibleBitmap(screen, w, h); g.SelectObject(dc, bmp)
        u.PrintWindow(self.window, dc, 2)
        info = struct.pack('<IiiHHIIiiII', 40, w, h, 1, 32, 0, 0, 0, 0, 0, 0); bits = ctypes.create_string_buffer(w * h * 4)
        g.GetDIBits(dc, bmp, 0, h, bits, ctypes.create_string_buffer(info), 0)
        path = OUT / (name + '.bmp'); path.write_bytes(struct.pack('<2sIHHI', b'BM', 54 + len(bits.raw), 0, 0, 54) + info + bits.raw)
        print('screenshot', path, flush=True)

    def close(self):
        u.PostMessageW(self.window, 0x0010, 0, 0)   # WM_CLOSE
        try: self.p.wait(30)
        except subprocess.TimeoutExpired: self.p.kill(); self.p.wait(10); check(False, 'the window closed on request (killed by PID)')
        time.sleep(5)   # its engine processes write their cookies and leave


def state(fae, target):
    return fae.js(target, '({cookie:(document.cookie.match(/fae_jar=[^;]*/g)||[]).join(), storage:localStorage.getItem("fae_jar")})')


def expect(fae, target, name, what):
    got = state(fae, target); check(got == {'cookie': 'fae_jar=' + name, 'storage': name}, f'{what}: {got}')


def clean():
    for d in ('sessions', 'profile', 'profiles'): shutil.rmtree(APP / d, ignore_errors=True)
    for f in APP.glob('*'):
        if f.name in ('session', 'containers', 'settings', 'profiles.txt', 'history', 'downloads', 'prototype.log') or f.name.startswith('adblock'): f.unlink()


OUT.mkdir(parents=True, exist_ok=True); clean(); fae = None
try:
    (APP / 'containers').write_bytes(b'fae-containers-1\n3\n1 1 0 "Perso"\n2 4 0 "Travail"\n')
    (APP / 'settings').write_bytes(b'browser-settings 1\nperformance=smooth\nconfirm-close-tabs=0\n')
    quoted = ''.join(f'"{SITE}"\n' for _ in NAMES)
    seed = f'browser-session-2\n0\n3\n{quoted}0\ntabgroup 1 0 "Live" 2 1 2\ncontainers 2 1 1 2 2\n'.encode()
    (APP / 'session').write_bytes(seed)
    fae = Fae(); fae.wait_pages(1); tabs = fae.by_tab()
    contexts = [t['browserContextId'] for t in tabs]
    check(len(set(contexts)) == 3, f'three tabs, three engine profiles: {[c[:8] for c in contexts]}')
    for name, t in zip(NAMES, tabs):
        check(fae.js(t['targetId'], 'location.hostname') == 'www.twitch.tv', f'{name}: {t["url"]}')
        check(state(fae, t['targetId']) == {'cookie': '', 'storage': None}, f'{name} starts without the test values')
    for name, t in zip(NAMES, tabs):
        fae.js(t['targetId'], f'document.cookie="fae_jar={name};domain=.twitch.tv;path=/;max-age=86400;Secure";localStorage.setItem("fae_jar","{name}")')
    for name, t in zip(NAMES, tabs): expect(fae, t['targetId'], name, f'{name} sees only its own')
    fae.shortcut(3011); fae.shot('containers-tabs')
    for name, t in zip(NAMES[1:], tabs[1:]):
        for how, script in (('popup', f'window.open("{SITE}directory","_blank","width=500,height=600"); 1'),
                            ('link', f'const a=document.createElement("a");a.href="{SITE}p/about";a.target="_blank";a.rel="noopener";document.body.appendChild(a);a.click(); 1')):
            before = {p['targetId'] for p in fae.pages()}
            fae.js(t['targetId'], script, gesture=True)
            new = []
            for _ in range(60):
                new = [p for p in fae.pages() if p['targetId'] not in before]
                if new and fae.js(new[0]['targetId'], 'document.readyState') == 'complete': break
                time.sleep(1)
            check(bool(new), f'{name}: the {how} opened')
            if new:
                check(new[0]['browserContextId'] == t['browserContextId'], f'{name}: the {how} is in the same engine profile ({new[0]["url"]})')
                expect(fae, new[0]['targetId'], name, f'{name} {how} reads')
                fae.shortcut(3010 + NAMES.index(name))
    for name, t in zip(NAMES, tabs): expect(fae, t['targetId'], name, f'{name} unchanged after popups and links')
    log = (APP / 'prototype.log').read_text(encoding='utf-8', errors='replace')
    check('CONTAINER adblock install failed' not in log and (APP / 'adblock-c1').exists(), 'the ad blocker is installed in the containers')
    fae.close()

    # Restart: Fae's own saved session, alone (the sessions folder is emptied, that one file handed back).
    saved = [f for f in (APP / 'sessions').glob('*') if f.is_file() and not f.suffix]   # not .hwnd / .tmp
    check(len(saved) == 1, f'one session saved: {[f.name for f in saved]}')
    text = saved[0].read_bytes(); print(text.decode(), flush=True)
    shutil.rmtree(APP / 'sessions'); (APP / 'session').write_bytes(text)
    (APP / 'settings').write_bytes(b'browser-settings 1\nperformance=smooth\nconfirm-close-tabs=0\ntabs-position=side\nclear-on-exit=1\n')
    fae = Fae(); fae.wait_pages(1); tabs = fae.by_tab(7)
    for name, t in zip(NAMES, tabs): expect(fae, t['targetId'], name, f'after restart, tab {NAMES.index(name) + 1} ({name}) restored in its jar')
    counts = {}
    for p in tabs:
        s = state(fae, p['targetId'])['storage']; counts[s] = counts.get(s, 0) + 1
        check(state(fae, p['targetId'])['cookie'] == f'fae_jar={s}', f'after restart {p["url"]} cookie and storage agree ({s})')
    check(counts == {'default': 1, 'jar1': 3, 'jar2': 3}, f'after restart every popup and link is back in its jar: {counts}')
    fae.shortcut(3011); fae.shot('containers-restored-side')

    # « Effacer en quittant » reaches every container, one with no open tab included.
    for i in (6, 5, 2):   # close every jar2 tab (Ctrl+W)
        fae.shortcut(3010 + i); fae.shortcut(ord('W'))
    check(len(fae.pages()) == 4, f'jar2 has no tab left: {len(fae.pages())} pages')
    fae.close()
    log = (APP / 'prototype.log').read_text(encoding='utf-8', errors='replace')
    check('clear data failed' not in log, 'no clear failed')
    check((APP / 'containers').read_bytes().count(b' 1 "') == 0, 'no container still owes a wipe')
    shutil.rmtree(APP / 'sessions', ignore_errors=True); (APP / 'session').write_bytes(seed)
    (APP / 'settings').write_bytes(b'browser-settings 1\nperformance=smooth\nconfirm-close-tabs=0\n')
    fae = Fae(); fae.wait_pages(1)
    for name, p in zip(NAMES, fae.by_tab()):
        got = state(fae, p['targetId']); check(got == {'cookie': '', 'storage': None}, f'{name} cleared at quitting: {got}')
    fae.shot('containers-group'); fae.close(); fae = None
finally:
    if fae and fae.p.poll() is None: fae.p.kill()
    shutil.rmtree(APP / 'sessions', ignore_errors=True)
print(f'{len(failed)} failed')
sys.exit(1 if failed else 0)
