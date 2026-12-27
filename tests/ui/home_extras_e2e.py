"""Home extras against the real app: py -3.12 tests/ui/home_extras_e2e.py <app folder> <screenshot folder> [step ...]
<app folder> holds a preview build (portable: its profile is beside fae.exe) and is WIPED of its profile files.
No global mouse or keyboard input: DevTools on a local port and messages to this run's own windows. Only the process
this script starts is ever closed, one at a time. Weather uses the real service (network needed for that step)."""
import base64, ctypes, http.server, json, os, shutil, socket, struct, subprocess, sys, threading, time, urllib.request, zlib
from ctypes import wintypes as W
from pathlib import Path

APP = Path(sys.argv[1]).resolve(); OUT = Path(sys.argv[2]).resolve(); PORT = 9347
u = ctypes.windll.user32
u.PostMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
u.SendMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, ctypes.c_void_p]
failed = []


def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what, flush=True)
    if not ok: failed.append(what)


def classname(h):
    c = ctypes.create_unicode_buffer(200); u.GetClassNameW(h, c, 200); return c.value


def windows(pid):
    out = []
    @ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
    def each(h, _):
        p = W.DWORD(); u.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid and u.IsWindowVisible(h):
            r = W.RECT(); u.GetWindowRect(h, ctypes.byref(r)); out.append((h, classname(h), (r.right - r.left) * (r.bottom - r.top)))
        return True
    u.EnumWindows(each, 0); return sorted(out, key=lambda x: -x[2])


def children(parent):
    out = []
    @ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
    def each(h, _): out.append(h); return True
    u.EnumChildWindows(parent, each, 0); return out


class CDP:
    def __init__(self, url):
        host, path = url[5:].split('/', 1); h, p = host.split(':')
        self.s = socket.create_connection((h, int(p)), timeout=30); key = base64.b64encode(os.urandom(16)).decode()
        self.s.sendall(f'GET /{path} HTTP/1.1\r\nHost: {host}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n'.encode())
        head = b''
        while b'\r\n\r\n' not in head: head += self.s.recv(1)
        assert b'101' in head.split(b'\r\n')[0], head; self.n = 0

    def _read(self, n):
        b = bytearray()
        while len(b) < n:
            c = self.s.recv(n - len(b)); assert c, 'socket closed'; b += c
        return bytes(b)

    def call(self, method, session=None, **params):
        self.n += 1; msg = {'id': self.n, 'method': method, 'params': params}
        if session: msg['sessionId'] = session
        data = json.dumps(msg).encode(); mask = os.urandom(4); size = len(data)
        head = bytes([0x81]) + (bytes([0x80 | size]) if size < 126 else bytes([0xFE]) + struct.pack('>H', size) if size < 65536 else bytes([0xFF]) + struct.pack('>Q', size))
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
    def __init__(self, *args, env=None):
        e = dict(os.environ, WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS=f'--remote-debugging-port={PORT}', BROWSER_NO_ONBOARDING='1', **(env or {}))
        self.p = subprocess.Popen([str(APP / 'fae.exe'), *args], cwd=APP, env=e)
        print('started fae.exe pid', self.p.pid, *args, flush=True)
        self.cdp = None; self.sessions = {}
        try:
            for _ in range(80):
                try:
                    info = json.load(urllib.request.urlopen(f'http://127.0.0.1:{PORT}/json/version', timeout=2))
                    self.cdp = CDP(info['webSocketDebuggerUrl']); break
                except OSError: time.sleep(.5)
            assert self.cdp, 'no DevTools endpoint'
            for _ in range(60):   # the engine may answer before the window is shown
                w = windows(self.p.pid)
                if w: break
                time.sleep(.5)
            assert w, 'no window'; self.window = w[0][0]
            self.size(1280, 800); self.home()
        except BaseException:
            self.p.kill(); raise

    def size(self, w, h): u.SetWindowPos(self.window, 0, 40, 40, w, h, 0x0014); time.sleep(1)

    def targets(self): return [t for t in self.cdp.call('Target.getTargets')['targetInfos'] if t['type'] == 'page']

    def session(self, target):
        if target not in self.sessions: self.sessions[target] = self.cdp.call('Target.attachToTarget', targetId=target, flatten=True)['sessionId']
        return self.sessions[target]

    def js(self, expression, target=None):
        r = self.cdp.call('Runtime.evaluate', self.session(target or self.tab), expression=expression, returnByValue=True, userGesture=True, awaitPromise=True)
        assert 'exceptionDetails' not in r, r['exceptionDetails']
        return r['result'].get('value')

    def wait(self, expression, seconds=15, target=None):
        end = time.time() + seconds
        while time.time() < end:
            try:
                v = self.js(expression, target)
                if v: return v
            except AssertionError: pass
            time.sleep(.15)
        return None

    def home(self):
        """The home tab: the about:blank page that carries the extras."""
        end = time.time() + 40
        while time.time() < end:
            for t in self.targets():
                if t['url'] == 'about:blank' or t['url'].startswith('data:text/html;charset=utf-8;base64,'):
                    self.tab = t['targetId']
                    if self.wait('!!document.querySelector("#fx-cog") && !!document.querySelector("#fx-cog").title', 3): time.sleep(.5); return
            time.sleep(.5)
        raise AssertionError('no home page with the cog: ' + str([t['url'][:60] for t in self.targets()]))

    def reload_wait(self):   # after wallpaper / theme changes the home page is rendered again
        time.sleep(2.5); self.home()

    def click(self, selector):
        assert self.wait(f'!!document.querySelector({json.dumps(selector)})'), 'absent: ' + selector
        self.js(f'document.querySelector({json.dumps(selector)}).click()'); time.sleep(.35)

    def panel(self):
        if self.js('document.querySelector("#fx-panel").hidden'): self.click('#fx-cog')

    def close_panel(self):
        if not self.js('document.querySelector("#fx-panel").hidden'): self.click('#fx-close')

    def toggle(self, key, on):
        self.panel()
        if self.js(f'document.querySelector(\'[data-id="{key}"]\').checked') != on: self.click(f'[data-id="{key}"]')

    def value(self, key, v):
        self.js(f'(()=>{{const e=document.querySelector(\'[data-id="{key}"]\');e.value="{v}";e.dispatchEvent(new Event("input",{{bubbles:true}}));e.dispatchEvent(new Event("change",{{bubbles:true}}))}})()'); time.sleep(.35)

    def duration(self, key, seconds):
        self.value(key + '2', seconds)

    def text(self, selector): return self.js(f'(document.querySelector({json.dumps(selector)})||{{}}).textContent||""')

    def shot(self, name):
        time.sleep(.4)
        data = self.cdp.call('Page.captureScreenshot', self.session(self.tab), format='png')['data']
        path = OUT / (name + '.png'); path.write_bytes(base64.b64decode(data)); print('screenshot', path, flush=True)

    def close(self):
        u.PostMessageW(self.window, 0x0010, 0, 0)
        t = time.time()
        try: self.p.wait(25); print("     closed in %.1f s" % (time.time() - t))
        except subprocess.TimeoutExpired:
            g = APP.parents[1] / 'tools/w64devkit/bin/gdb.exe'
            if g.exists(): r = subprocess.run([str(g), '-batch', '-p', str(self.p.pid), '-ex', 'thread apply all bt 12'], capture_output=True, text=True, errors='replace', timeout=90); (OUT / 'hang.txt').write_text(r.stdout + r.stderr, encoding='utf-8')
            print('     still up:', [(c, a) for _, c, a in windows(self.p.pid)], 'target', self.window, [h for h, _, _ in windows(self.p.pid)]); print('\n'.join(log().splitlines()[-8:])); self.p.kill(); self.p.wait(10); check(False, 'the window closed on request (killed by PID)')
        time.sleep(3)


def saved():
    f = APP / 'home-extras'
    return dict(l.split('=', 1) for l in f.read_text(encoding='utf-8').splitlines() if '=' in l) if f.exists() else {}


def log(): return (APP / 'prototype.log').read_text(encoding='utf-8', errors='replace') if (APP / 'prototype.log').exists() else ''


def picture(path):
    """A busy test picture (PNG, stdlib): colour ramps and white / black squares."""
    w, h = 1600, 1000
    rows = bytearray()
    for y in range(h):
        rows.append(0)
        for x in range(w):
            sq = ((x // 80) + (y // 80)) % 5
            rows += bytes((255, 255, 255)) if sq == 0 else bytes((0, 0, 0)) if sq == 1 else bytes((x * 255 // w, y * 255 // h, 180))
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(bytes(rows), 6)) + chunk(b'IEND', b''))


def pick_file(fae, path):
    """Fills this run's own file dialog and presses its Open button, by messages."""
    end = time.time() + 20; dialog = None
    while time.time() < end and not dialog:
        dialog = next((h for h, c, _ in windows(fae.p.pid) if c == '#32770'), None); time.sleep(.3)
    if not dialog: return False
    time.sleep(1.5)
    edits = [h for h in children(dialog) if classname(h) == 'Edit' and u.IsWindowVisible(h) and classname(u.GetParent(h)) == 'ComboBox']
    if not edits: return False
    u.SendMessageW(edits[0], 0x000C, 0, ctypes.cast(ctypes.c_wchar_p(str(path)), ctypes.c_void_p))   # WM_SETTEXT
    u.PostMessageW(u.GetDlgItem(dialog, 1), 0x00F5, 0, 0)   # BM_CLICK on « Open »
    for _ in range(40):
        time.sleep(.3)
        if not any(h == dialog for h, _, _ in windows(fae.p.pid)): return True
    return False


BASE = b'browser-settings 1\nnew-tab-page=blank\nplume=1\nconfirm-close-tabs=0\nrestore-tabs=0\n'


def clean(settings=BASE):
    for d in ('sessions', 'profile', 'profiles'): shutil.rmtree(APP / d, ignore_errors=True)
    for f in APP.glob('*'):
        if f.is_file() and (f.name in ('session', 'containers', 'settings', 'profiles.txt', 'history', 'downloads', 'prototype.log', 'theme', 'fae-theme.json') or f.name.startswith(('adblock', 'home-'))): f.unlink()
    (APP / 'settings').write_bytes(settings)


# ---- steps -------------------------------------------------------------------------------------------------------
def step_wallpaper():
    clean(); source = OUT / 'source-picture.png'; picture(source)
    f = Fae()
    try:
        f.shot('01-default-ascii-nothing-on')
        check(f.wait('typeof window.faeHome==="function" && document.querySelector("#champ").width>600'), 'the ASCII script runs: canvas sized')
        check(not f.js('!!document.querySelector("#fx-wall")') and f.js('!document.querySelector("#fx-widgets").childElementCount'), 'all off: the drawing and the cog only')
        f.panel(); f.shot('02-sheet-all-off')
        f.click('[data-id="pick"]'); check(pick_file(f, source), 'the Windows file selector opened and took the path')
        f.reload_wait()
        check((APP / 'home-wallpaper.jpg').exists(), 'own copy in the profile')
        source.unlink()
        check(f.wait('!!document.querySelector("#fx-wall img") && document.querySelector("#fx-wall img").naturalWidth>0'), 'wallpaper shown')
        check(f.js('getComputedStyle(document.querySelector("#champ")).visibility') == 'hidden', 'ASCII canvas hidden over a wallpaper')
        f.panel(); f.shot('03-wallpaper-dim40-sheet')
        f.value('dim', 70); f.value('blur', 12)
        check(saved().get('dim') == '70' and saved().get('blur') == '12', f'sliders saved: {saved().get("dim")} {saved().get("blur")}')
        check(f.js('document.querySelector("#fx-wall div").style.opacity') == '0.7' and 'blur(12px)' in f.js('document.querySelector("#fx-wall img").style.filter'), 'sliders applied live')
        f.close_panel(); f.shot('04-wallpaper-dim70-blur12')
    finally: f.close()
    f = Fae()
    try:
        check(f.wait('!!document.querySelector("#fx-wall img") && document.querySelector("#fx-wall img").naturalWidth>0'), 'after restart, source deleted: wallpaper still there')
        check(f.js('document.querySelector("#fx-wall div").style.opacity') == '0.7', 'after restart: dim kept')
        # an unreadable file keeps the old picture and says why
        bad = OUT / 'not-a-picture.png'; bad.write_text('nope'); before = (APP / 'home-wallpaper.jpg').read_bytes()
        f.panel(); f.click('[data-id="pick"]'); check(pick_file(f, bad), 'selector took the broken file'); time.sleep(2)
        check(f.wait('!!document.querySelector("#fx-panel [role=alert]")') and (APP / 'home-wallpaper.jpg').read_bytes() == before, 'broken picture: message, old one kept')
        f.shot('05-wallpaper-unreadable')
        f.click('[data-id="remove"]'); f.reload_wait()
        check(not (APP / 'home-wallpaper.jpg').exists() and not f.js('!!document.querySelector("#fx-wall")'), 'removed')
        check(f.js('getComputedStyle(document.querySelector("#champ")).visibility') == 'visible', 'the drawing is back')
    finally: f.close()


def step_timer():
    clean(); f = Fae()
    try:
        f.toggle('timer', True); f.value('duration1', 0); f.duration('duration', 6); check(saved().get('duration') == '6', 'duration to the second')
        f.close_panel(); t0 = time.time(); f.click('[data-id="timer:start"]')
        time.sleep(1.5); f.shot('10-timer-running')
        check(f.text('#fx-timer .fx-big') in ('00:05', '00:04'), 'counting: ' + f.text('#fx-timer .fx-big'))
        f.click('[data-id="timer:pause"]'); held = f.text('#fx-timer .fx-big'); time.sleep(2)
        check(f.text('#fx-timer .fx-big') == held, 'paused: holds ' + held)
        f.click('[data-id="timer:start"]'); t1 = time.time()
        left = int(saved()['countdown-end']) / 1000 - time.time()
        check(f.wait('document.querySelector("#fx-timer").textContent.includes("00:00")', 12), 'reaches 00:00')
        check(abs((time.time() - t1) - left) < 1.0, f'ends on time (expected {left:.2f} s, saw {time.time() - t1:.2f} s)')
        check(f.wait('!!document.querySelector("#fx-timer .fx-detail")', 5) and 'HOME countdown ended' in log(), 'end said on the card and by Fae')
        f.shot('11-timer-ended')
        # restart: wall-clock time, not ticks
        f.panel(); f.value('duration1', 1); f.duration('duration', 0); f.close_panel()
        f.click('[data-id="timer:start"]'); t2 = time.time()
    finally: f.close()
    time.sleep(3); f = Fae()
    try:
        shown = f.wait('document.querySelector("#fx-timer .fx-big").textContent'); expected = 60 - (time.time() - t2)
        m, s = map(int, shown.split(':')); check(abs(m * 60 + s - expected) <= 1.5, f'closed and reopened: shows {shown}, expected {expected:.1f} s')
        # no home page at all: the alarm still rings
        f.click('[data-id="timer:reset"]'); f.panel(); f.value('duration1', 0); f.duration('duration', 4); f.close_panel()
        rings = log().count('HOME countdown ended'); f.click('[data-id="timer:start"]')
        f.cdp.call('Page.navigate', f.session(f.tab), url='data:text/html,gone'); time.sleep(6)
        check(log().count('HOME countdown ended') == rings + 1, 'home page left: still rings once')
    finally: f.close()
    # ended while the browser was closed
    (APP / 'home-extras').write_text('timer=1\nduration=10\ncountdown-end=1000\n'); f = Fae()
    try: check(f.wait('document.querySelector("#fx-timer").textContent.includes("00:00")'), 'ended while closed: shown ended')
    finally: f.close()


def step_pomodoro():
    clean(); f = Fae()
    try:
        f.toggle('pomodoro', True)
        for key, sec in (('work', 3), ('short', 2), ('long', 4)): f.value(key + '1', 0); f.duration(key, sec)
        f.value('cycles', 2); f.toggle('auto', True)
        check([saved().get(k) for k in ('work', 'short', 'long', 'cycles', 'auto')] == ['3', '2', '4', '2', '1'], 'custom durations saved')
        f.close_panel(); f.click('[data-id="pomo:start"]'); t0 = time.time(); seen = []
        while time.time() - t0 < 16:
            phase = saved().get('phase'), saved().get('done')
            if not seen or seen[-1][0] != phase: seen.append((phase, round(time.time() - t0, 1))); f.shot(f'20-pomodoro-{len(seen)}')
            time.sleep(.2)
        print('phases', seen)
        check([p for p, _ in seen[:5]] == [('0', '0'), ('1', '1'), ('0', '1'), ('2', '2'), ('0', '0')], 'work, short, work, long, work')
        check(all(abs(a - b) <= 1.6 for (_, a), b in zip(seen[1:5], (3, 5, 8, 12))), 'each change on time (3, 5, 8, 12 s)')
        f.click('[data-id="pomo:reset"]'); f.toggle('auto', False); f.close_panel()
        f.click('[data-id="pomo:start"]'); time.sleep(4.5)
        check(saved().get('phase') == '1' and saved().get('pomo-end') == '0', 'auto off: waits on the next phase')
        f.shot('21-pomodoro-auto-off-waiting')
        f.click('[data-id="pomo:skip"]'); check(saved().get('phase') == '0', 'skip')
        f.click('[data-id="pomo:start"]'); time.sleep(.5); f.click('[data-id="pomo:pause"]'); held = saved().get('pomo-left')
    finally: f.close()
    f = Fae()
    try: check(saved().get('pomo-left') == held and f.wait('!!document.querySelector("#fx-pomo .fx-paused")'), 'paused pomodoro survives a restart')
    finally: f.close()


def step_weather():
    clean(); f = Fae()
    try:
        time.sleep(2); check('HOME weather' not in log(), 'widget off: no request')
        f.toggle('weather', True); f.close_panel(); f.shot('30-weather-no-city')
        f.click('[data-id="choose-city"]'); check(f.js('document.activeElement.id') == 'fx-city', 'Choose opens the sheet on the city field')
        f.value('city', 'Lyon'); f.click('[data-id="search"]')
        check(f.wait('document.querySelectorAll("#fx-places button").length>0', 25), 'real search finds cities')
        f.shot('31-weather-results'); f.click('[data-id="place:0"]')
        check(f.wait('/°C/.test(document.querySelector("#fx-weather").textContent)', 25), 'real forecast: ' + f.text('#fx-weather'))
        f.close_panel(); f.shot('32-weather-lyon')
        check(saved().get('place') == 'Lyon', 'city saved')
    finally: f.close()
    f = Fae(env={'FAE_WEATHER_BASE': 'http://127.0.0.1:9'})
    try:
        check(f.wait('!!document.querySelector(\'#fx-weather [data-id="weather"]\')', 40), 'offline: said, with Try again: ' + f.text('#fx-weather'))
        f.shot('33-weather-offline'); f.click('[data-id="weather"]'); check(f.wait('!!document.querySelector(\'#fx-weather [data-id="weather"]\')', 40), 'retry offline stays in error')
    finally: f.close()
    requests = log().count('HOME weather')
    f = Fae('--private')
    try:
        time.sleep(3); check(not f.js('!!document.querySelector("#fx-weather")') and log().count('HOME weather') == requests, 'private window: no weather, no request')
        f.panel(); check(not f.js('!!document.querySelector(\'[data-id="weather"]\')||!!document.querySelector(\'[data-id="pick"]\')'), 'private sheet: no weather, no wallpaper')
        f.shot('34-private-sheet')
    finally: f.close()


def step_toggles():
    clean(); (APP / 'home-extras').write_text('weather=1\ntimer=1\npomodoro=1\nplace=Lyon\nlat=45.75\nlon=4.85\n'); f = Fae()
    try:
        f.wait('/°C/.test(document.querySelector("#fx-weather").textContent)', 25); f.shot('40-all-widgets')
        for key, cell in (('weather', 'weather'), ('timer', 'timer'), ('pomodoro', 'pomo')):
            f.toggle(key, False); check(not f.js(f'!!document.querySelector("#fx-{cell}")'), key + ' off: gone')
            others = f.js('document.querySelectorAll(".fx-cell").length'); check(others == 2, f'{key} off: the two others stay ({others})')
            f.toggle(key, True); check(f.wait(f'!!document.querySelector("#fx-{cell}")'), key + ' on again')
        f.shot('41-sheet-all-on')
        for t in ('mouseover',): pass
        f.cdp.call('Input.dispatchKeyEvent', f.session(f.tab), type='keyDown', key='Escape', code='Escape', windowsVirtualKeyCode=27); time.sleep(.4)
        check(f.js('document.querySelector("#fx-panel").hidden && document.activeElement.id=="fx-cog"'), 'Escape closes, focus back on the cog')
        f.js('document.querySelector("#q").focus()'); f.cdp.call('Input.insertText', f.session(f.tab), text='bonjour')
        check(f.js('document.querySelector("#q").value') == 'bonjour', 'the ASCII search still takes text'); f.js('document.querySelector("#q").value=""')
        f.size(1280, 640); f.shot('42-1280x640'); f.size(720, 700); f.shot('43-narrow'); f.size(1280, 800)
    finally: f.close()


# What the page centres and writes, against the widgets: how many pixels of one lie on the other.
OVERLAP = '''(()=>{const box=e=>e.getBoundingClientRect(),seen=e=>e&&e.offsetParent!==null||e&&getComputedStyle(e).position==='fixed'&&getComputedStyle(e).display!=='none';
const w=document.querySelector('#fx-widgets'),out=[];if(!w||!w.offsetHeight)return JSON.stringify({shown:false,out});const a=box(w);
for(const s of ['.recherche','.search','.heure','.clock','.date','.hello','.resume','.dock','#fx-cog']){const e=document.querySelector(s);if(!seen(e)||getComputedStyle(e).visibility==='hidden')continue;const b=box(e);
const x=Math.min(a.right,b.right)-Math.max(a.left,b.left),y=Math.min(a.bottom,b.bottom)-Math.max(a.top,b.top);if(x>0&&y>0&&b.width&&b.height)out.push([s,Math.round(x),Math.round(y)])}
const f=document.querySelector('.recherche,.search'),q=f&&box(f),d=document.querySelector('.heure');
if(q&&seen(d)&&getComputedStyle(d).visibility!=='hidden'){const b=box(d);if(Math.min(q.right,b.right)>Math.max(q.left,b.left)&&Math.min(q.bottom,b.bottom)+4>Math.max(q.top,b.top))out.push(['date/search',Math.round(b.top-q.bottom)])}
return JSON.stringify({shown:true,strip:!!document.querySelector('.fx-strip'),out,inside:a.left>=0&&a.right<=innerWidth&&a.top>=0&&a.bottom<=innerHeight,cut:[...w.querySelectorAll('.fx-cell')].some(c=>c.scrollWidth>c.clientWidth+1),field:!!q&&q.top>=0&&q.bottom<=innerHeight,page:[innerWidth,innerHeight]})})()'''


def started():
    """Fae, started again when the engine did not answer in time (a PC short of memory): a start is not what is measured."""
    for left in (2, 1, 0):
        try: return Fae()
        except (OSError, AssertionError) as e:
            print('     start failed:', e, flush=True); time.sleep(5)
            if not left: raise


def step_layout():
    for page, base in (('ascii', BASE), ('calme', BASE.replace(b'new-tab-page=blank', b'new-tab-page=calm'))):
        for name, on in (('all', 'weather=1\ntimer=1\npomodoro=1\n'), ('one', 'pomodoro=1\n')):
            clean(base); (APP / 'home-extras').write_text(on + 'place=Lyon\nlat=45.75\nlon=4.85\n'); f = started()
            try:
                for w, h in ((1600, 900), (1280, 800), (1100, 760), (1000, 700), (960, 640), (820, 900), (720, 700), (720, 600), (560, 700)):
                    f.size(w, h); time.sleep(1); r = json.loads(f.js(OVERLAP)); label = f'{page} {name} {w}x{h}'
                    check(r['shown'] and not r['out'] and r['inside'] and not r['cut'] and r['field'], f'{label}: nothing under the widgets {r}')
                    if (w, h) in ((1280, 800), (960, 640), (720, 700), (720, 600), (560, 700)): f.shot(f'60-{page}-{name}-{w}x{h}')
                f.size(1280, 800); f.panel(); time.sleep(1); r = json.loads(f.js(OVERLAP)); check(not r['out'], f'{page} {name}, sheet open: {r}'); f.shot(f'61-{page}-{name}-sheet')
                f.close_panel(); time.sleep(1); r = json.loads(f.js(OVERLAP)); check(not r['strip'] and not r['out'], f'{page} {name}: beside the search again {r}')
            finally: f.close()


def step_security():
    clean(); (APP / 'home-extras').write_text('timer=0\n'); picture(APP / 'home-wallpaper.jpg')

    class Page(http.server.BaseHTTPRequestHandler):
        def do_GET(s): s.send_response(200); s.send_header('Content-Type', 'text/html'); s.end_headers(); s.wfile.write(b'<title>evil</title><body>web page')
        def log_message(s, *a): pass
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Page); threading.Thread(target=server.serve_forever, daemon=True).start()
    f = Fae()
    try:
        token = f.js('[...document.scripts].map(s=>(s.textContent.match(/\\)\\("([0-9a-f]{32})"\\)/)||[])[1]).find(Boolean)')
        check(bool(token), 'token read from our own page (the test knows it; web content cannot)')
        post = lambda cmd, tok=token: f'chrome.webview.postMessage("fae-home:{tok}:x:{cmd}")'
        f.js(post('set:timer:1', '0' * 32)); time.sleep(1); check(saved().get('timer') == '0', 'home page, wrong token: ignored')
        f.cdp.call('Page.navigate', f.session(f.tab), url=f'http://127.0.0.1:{server.server_port}/'); time.sleep(3)
        check(f.js('document.title') == 'evil', 'the tab is on a web page')
        check(f.js('typeof window["_fx' + token + '"]') == 'undefined', 'no entry point left in the web page')
        for cmd in ('set:timer:1', 'remove', 'pick', 'ready', 'set:weather:1'): f.js(post(cmd))
        time.sleep(2)
        check(saved().get('timer') == '0' and saved().get('weather', '0') == '0' and (APP / 'home-wallpaper.jpg').exists(), 'web page, even with the token: nothing changes')
        check(not any(c == '#32770' for _, c, _ in windows(f.p.pid)), 'web page cannot open the file selector')
        before = {t['targetId'] for t in f.targets()}
        f.js('window.w=window.open("about:blank","_blank","width=400,height=300"); 1'); time.sleep(3)
        new = [t for t in f.targets() if t['targetId'] not in before]
        if new:
            f.js(post('set:timer:1'), new[0]['targetId']); f.js(post('remove'), new[0]['targetId']); time.sleep(1.5)
            check(saved().get('timer') == '0' and (APP / 'home-wallpaper.jpg').exists(), 'about:blank popup of a web page: ignored')
        else: print('     (popup blocked by the engine: nothing to post from)')
        f.js('const i=document.createElement("iframe");document.body.append(i);i.contentWindow.chrome&&i.contentWindow.chrome.webview&&i.contentWindow.' + post('set:timer:1') + '; 1'); time.sleep(1)
        check(saved().get('timer') == '0', 'frame inside a web page: ignored')
    finally: f.close(); server.shutdown()


THEMES = {
    'light': {"colors": {"frame": "#e9e7ef", "active_tab": "#fbfaff", "field": "#ffffff", "text": "#1d1a2b"}},
    'parasite': {"colors": {"frame": "#0a0a12", "active_tab": "#12121f", "panel": "#12121f", "field": "#0a0a12", "text": "#e8e6f0", "accent": "#ff2d7a", "folder": "#00e5ff", "line": "#2a2a3f"} , "radius": {"control": 0, "field": 0, "panel": 0, "popup": 0}},
}
THEMES['parasite']['colors'].pop('line')   # not a key on this branch
THEMES['override'] = {"colors": {"home_field_from": "#00ff00", "home_field_to": "#00ff00", "home_name_from": "#ffd93d", "home_name_to": "#ffd93d"}}


def step_themes():
    for calm in (False, True):
        clean(BASE.replace(b'new-tab-page=blank', b'new-tab-page=calm') if calm else BASE)
        (APP / 'home-extras').write_text('timer=1\npomodoro=1\nweather=1\nplace=Lyon\nlat=45.75\nlon=4.85\n')
        page = 'calme' if calm else 'ascii'; f = Fae()
        try:
            time.sleep(5); f.shot(f'50-{page}-default')
            for name, theme in THEMES.items():
                if calm and name == 'override': continue
                (APP / 'fae-theme.json').write_text(json.dumps(theme)); f.reload_wait(); time.sleep(5); f.shot(f'50-{page}-{name}')
                if name == 'parasite':
                    check(f.js('getComputedStyle(document.querySelector(".fx-cell button")).borderRadius') == '0px', f'{page}: theme applied live, square corners')
                    check(f.js('getComputedStyle(document.querySelector(".fx-cell")).paddingTop') == '16px', f'{page}: cells padded')
                    if not calm: check(f.wait('typeof window.faeHome==="function" && document.querySelector("#champ").width>600'), 'the themed ASCII drawing runs')
                    if not calm: check(f.js('getComputedStyle(document.documentElement).getPropertyValue("--peche").trim().toUpperCase()') == '#FF2D7A', 'ASCII inks follow the theme')
                    f.panel(); f.shot(f'51-{page}-{name}-sheet'); f.close_panel()
            (APP / 'fae-theme.json').unlink(); f.reload_wait()
            source = OUT / 'source-picture.png'; picture(source)
            f.panel(); f.click('[data-id="pick"]'); pick_file(f, source); f.reload_wait(); f.close_panel(); time.sleep(3); f.shot(f'52-{page}-wallpaper')
            (APP / 'fae-theme.json').write_text(json.dumps(THEMES['light'])); f.reload_wait(); time.sleep(3); f.shot(f'53-{page}-wallpaper-light')
        finally: f.close()


STEPS = {'wallpaper': step_wallpaper, 'timer': step_timer, 'pomodoro': step_pomodoro, 'weather': step_weather, 'toggles': step_toggles, 'layout': step_layout, 'security': step_security, 'themes': step_themes}
OUT.mkdir(parents=True, exist_ok=True)
for name in (sys.argv[3:] or STEPS):
    print('== ' + name, flush=True)
    try: STEPS[name]()
    except Exception as e:
        import traceback; traceback.print_exc(); check(False, f'{name}: {e}')
print('%d failed' % len(failed)); sys.exit(bool(failed))
