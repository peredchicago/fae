"""An unloaded tab always comes back: py -3.12 tests/ui/tab_revive_e2e.py <app folder> <work folder> [stop|down|none|lost|group|engine|kept|notify]
<app folder> holds a preview build (portable) and is WIPED of its profile files. Local server, DevTools on a local port,
posted messages to this run's own window only; only the processes this script starts are ever ended.
stop: the first load of a tab that comes back is stopped, then « Reload ». down: the site cannot be reached then, « Reload »
once it can. none: an address without a page is asked once. lost: the engine never answers the tab's start.
group: every page of the window goes with its folded group, « Settings » in front. engine: the engine's process dies.
kept: « Keep loaded » in the tab's menu, over a selection, a folded group and a restart.
notify: a site that may notify keeps its page out of sight, notifies from there, and loads by itself after a restart."""
import http.server, os, shutil, sys, threading, time
from pathlib import Path

src = (Path(__file__).parent / 'containers_e2e.py').read_text(encoding='utf-8')
exec(src[:src.index('def state(fae, target):')].replace("'twitch.tv' in t['url']", "'127.0.0.1' in t['url']").replace('PORT = 9333', 'PORT = 9371'))
exec(src[src.index('def clean():'):src.index('OUT.mkdir(')])
OUT.mkdir(parents=True, exist_ok=True)
STEPS = sys.argv[3:] or ['stop', 'down', 'none', 'lost', 'group', 'engine', 'kept', 'notify']
flowing = threading.Event(); flowing.set(); dropping = threading.Event(); live = []; asked = []


class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        asked.append(self.path[1:]); flowing.wait(120)
        if dropping.is_set(): self.connection.close(); return
        if self.path == '/none': self.send_response(204); self.end_headers(); return
        body = f'<!doctype html><title>{self.path}</title><body style="height:4000px">{self.path}'.encode()
        try:
            self.send_response(200); self.send_header('Content-Type', 'text/html'); self.send_header('Cache-Control', 'no-store')
            self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)
        except OSError: pass

    def log_message(self, *a): pass


server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Page); server.daemon_threads = True
threading.Thread(target=server.serve_forever, daemon=True).start()
SITE = f'http://127.0.0.1:{server.server_port}/'
def log(): return (APP / 'prototype.log').read_text(encoding='utf-8', errors='replace')


def until(test, seconds):
    end = time.time() + seconds
    while time.time() < end:
        try:
            if test(): return True
        except (AssertionError, KeyError, OSError): pass
        time.sleep(.25)
    return False


def start(names, extra='', settings='', fresh=True, pages=True, **env):
    def silent():
        with socket.socket() as k: return k.connect_ex(('127.0.0.1', PORT)) != 0
    check(until(silent, 60), 'the engine of the run before has left')
    if fresh:
        clean(); (APP / 'ui-language').write_bytes(b'browser-ui-language 1\nlanguage=en\n')
        (APP / 'settings').write_bytes(('browser-settings 1\nconfirm-close-tabs=0\nrestore-tabs=1\nkeep-tabs=1\nad-block=0\n' + settings).encode())
        (APP / 'session').write_bytes((f'browser-session-2\n0\n{len(names)}\n' + ''.join(f'"{SITE}{n}"\n' for n in names) + '0\n' + extra).encode())
    os.environ['BROWSER_TEST_TAB_GRACE_MS'] = '1000'
    for k in ('BROWSER_TEST_CONTROLLER_LOST', 'BROWSER_TEST_CONTROLLER_FAILS'): os.environ.pop(k, None)
    os.environ.update(env); fae = Fae() if pages else Bare(); live.append(fae)
    if pages: fae.wait_pages(1)
    return fae


class Bare(Fae):
    """Without DevTools: no page, so its port may never open."""
    def __init__(self):
        self.p = subprocess.Popen([str(APP / 'fae.exe')], cwd=APP, env=dict(os.environ, BROWSER_NO_ONBOARDING='1')); print('started fae.exe pid', self.p.pid, flush=True)
        assert until(lambda: windows(self.p.pid), 30), 'no window'
        self.window = windows(self.p.pid)[0][0]


def tab(fae, i, wait=.5): u.PostMessageW(fae.window, 0x8001, 3010 + i, 0); time.sleep(wait)
def key(fae, command, wait=1): u.PostMessageW(fae.window, 0x8001, command, 0); time.sleep(wait)


def seen(fae, name):
    """The page `name` is on screen, alive: it answers and says it is visible."""
    return any(t['url'] == SITE + name and fae.js(t['targetId'], 'document.visibilityState+document.title') == f'visible/{name}' for t in fae.pages())


def leave(fae, name, order):
    """Shows each tab of `order` until the page `name` is unloaded."""
    for i in order: tab(fae, i, 3)
    return until(lambda: not any(t['url'] == SITE + name for t in fae.pages()), 15)


def kept(): return [x for f in (APP / 'sessions').glob('*') if f.is_file() and not f.suffix for x in f.read_text(encoding='utf-8').splitlines() if x.startswith('kept')]
def here(fae): return sorted(t['url'][len(SITE):] for t in fae.pages())


def step_kept():
    import comtypes.client
    comtypes.client.GetModule('UIAutomationCore.dll')
    from comtypes.gen import UIAutomationClient as UIA
    names = globals(); names.update(comtypes=comtypes, UIA=UIA, auto=comtypes.client.CreateObject('{ff48dba4-60ef-4201-aa87-54103eef594e}', interface=UIA.IUIAutomation))
    menus = (Path(__file__).parent / 'sound_mute_e2e.py').read_text(encoding='utf-8')
    exec(menus[menus.index('def elements(fae):'):menus.index('def panel(')] + menus[menus.index('def menu('):menus.index('def has(')], names)
    fae = start(['a', 'b', 'c', 'd']); until(lambda: seen(fae, 'a'), 20); menu(fae, 'Keep loaded', shot='kept-menu'); check(kept() == ['kept 1 0'], f'one tab, saved: {kept()}')
    for i in (1, 2, 3): tab(fae, i, 3)
    check(until(lambda: here(fae) == ['a', 'c', 'd'], 20), f'a stays loaded beside the latest one left (keep-tabs=1), b goes: {here(fae)}'); tab(fae, 0, 2); menu(fae, shot='kept-menu-on')
    fae.close(); fae = start([], fresh=False); until(lambda: fae.pages(), 20); check(kept() == ['kept 1 0'], f'after a restart: {kept()}')
    for i in (0, 1, 2, 3): tab(fae, i, 3)
    check(until(lambda: here(fae) == ['a', 'c', 'd'], 20), f'after a restart: a stays once shown, b goes: {here(fae)}')
    menu(fae, 'Keep loaded'); check(kept() == [], f'chosen again: off {kept()}'); check(until(lambda: here(fae) == ['c', 'd'], 20), f'and a goes too: {here(fae)}')
    tabs = [e.CurrentBoundingRectangle for i, _, e, h in elements(fae) if i == 'Tab' and h == fae.window]
    for r in tabs[1:3]:   # Ctrl+click: b and c join d in the selection
        q = W.POINT((r.left + r.right) // 2, (r.top + r.bottom) // 2); u.ScreenToClient(fae.window, ctypes.byref(q)); at = (q.y << 16) | (q.x & 0xFFFF)
        u.PostMessageW(fae.window, 0x0201, 9, at); u.PostMessageW(fae.window, 0x0202, 8, at); time.sleep(.5)
    every = elements; names['elements'] = lambda f: [x for x in every(f) if x[0] != 'Tab' or x[2].CurrentBoundingRectangle.left != tabs[0].left]   # the menu of b, inside the selection
    menu(fae, 'Keep loaded'); names['elements'] = every; check(kept() == ['kept 3 1 2 3'], f'over the selection: {kept()}'); fae.close()
    fae = start(['a', 'b', 'c'], extra='tabgroup 1 0 "G" 2 0 1\nkept 1 0\n', settings='unload-collapsed=1\n'); until(lambda: seen(fae, 'a'), 20); tab(fae, 1, 3); tab(fae, 2, 3); key(fae, 6000, 1)
    check(until(lambda: here(fae) == ['a', 'c'], 25), f'folded group: a stays, b goes: {here(fae)}'); fae.close()


def step_notify():
    """The permission is written in the engine's own profile, as the person's « Allow » leaves it."""
    import json
    prefs = APP / 'profile' / 'EBWebView' / 'Default' / 'Preferences'
    def allow(on):
        d = json.loads(prefs.read_text(encoding='utf-8')); rules = d.setdefault('profile', {}).setdefault('content_settings', {}).setdefault('exceptions', {}).setdefault('notifications', {})
        rules.clear(); rules.update({SITE[:-1] + ',*': {'last_modified': '13400000000000000', 'setting': 1}} if on else {}); prefs.write_text(json.dumps(d), encoding='utf-8')
    fae = start(['a', 'b', 'c']); check(until(lambda: seen(fae, 'a'), 20), 'a is on screen'); check(leave(fae, 'a', (1, 2)), 'nothing allowed: a goes'); fae.close(); time.sleep(3)
    allow(True); asked.clear(); fae = start([], fresh=False); print('     asked at once:', asked, flush=True)
    check(until(lambda: here(fae) == ['a', 'b', 'c'], 30), f'allowed: every tab of the site loads by itself: {here(fae)}'); check('may notify: loaded out of sight' in log(), 'and says so')
    check(sum(fae.js(t['targetId'], 'document.visibilityState') == 'visible' for t in fae.pages()) == 1, 'one page on screen, the others stay behind')
    for i in (0, 1, 2, 0): tab(fae, i, 3)
    time.sleep(12); check(here(fae) == ['a', 'b', 'c'], f'left in turn, none goes: {here(fae)}'); check('TABS sleeping' not in log().split('may notify: loaded')[-1], 'none sleeps')
    b = next(t['targetId'] for t in fae.pages() if t['url'] == SITE + 'b'); before = log().count('NOTIFICATION'); fae.js(b, "void new Notification('b', {silent: true})")
    check(until(lambda: log().count('NOTIFICATION') > before, 10), 'its notification reaches Fae from out of sight'); print('    ', [x[-60:] for x in log().splitlines() if 'NOTIFICATION' in x], flush=True)
    fae.close(); time.sleep(3); allow(False); asked.clear(); fae = start([], fresh=False); time.sleep(14); check(len(here(fae)) == 1, f'no longer allowed: only the tab shown loads: {here(fae)}'); fae.close()


def step_stop():
    fae = start(['a', 'b', 'c']); check(until(lambda: seen(fae, 'a'), 20), 'a is on screen')
    check(leave(fae, 'a', (1, 2)), 'a is unloaded'); flowing.clear(); tab(fae, 0, 3)
    key(fae, ord('R'), 2); flowing.set(); fae.shot('stop-stopped')
    back = until(lambda: seen(fae, 'a'), 8); print('     back after one press:', back, flush=True)
    if not back: key(fae, ord('R'), 1)
    check(until(lambda: seen(fae, 'a'), 15), 'the load stopped, then Reload: a is back'); fae.shot('stop-reloaded')
    fae.close()


def step_down():
    fae = start(['a', 'b', 'c']); check(until(lambda: seen(fae, 'a'), 20), 'a is on screen'); check(leave(fae, 'a', (1, 2)), 'a is unloaded')
    dropping.set(); tab(fae, 0, 6); fae.shot('down-error'); check('ERROR PAGE' in log(), 'the site is down: the error page'); dropping.clear(); key(fae, ord('R'), 1)
    check(until(lambda: seen(fae, 'a'), 10), 'the site is back, Reload pressed once: a is back'); key(fae, ord('R'), 1); check(until(lambda: seen(fae, 'a'), 10), 'an ordinary Reload still works'); fae.close()


def step_none():
    fae = start(['a', 'none']); check(until(lambda: seen(fae, 'a'), 20), 'a is on screen'); asked.clear(); tab(fae, 1, 25); check(asked.count('none') == 1, f'asked once in 25 s: {asked}')
    key(fae, ord('R'), 3); check(asked.count('none') == 2, f'Reload asks it again: {asked}'); fae.shot('none'); fae.close()


def step_lost():
    """The first tab's start gets no answer: no page at all, so DevTools may leave too; the local server says who came."""
    for pressed in (True, False):
        asked.clear(); fae = start(['a', 'b', 'c'], pages=False, BROWSER_TEST_CONTROLLER_LOST='1'); check(until(lambda: 'the answer is lost' in log(), 20), 'the start of a got no answer')
        t = time.time()
        if pressed: time.sleep(2); key(fae, ord('R'), 1); fae.shot('lost-reload')
        check(until(lambda: 'a' in asked, 7 if pressed else 40), 'Reload starts a again' if pressed else 'nothing pressed: a comes back by itself'); print(f'     after {time.time() - t:.1f} s', flush=True)
        time.sleep(2); fae.shot('lost-end'); fae.close()


def step_group():
    fae = start(['a', 'b'], extra='tabgroup 1 0 "G" 2 0 1\n', settings='unload-collapsed=1\n'); until(lambda: seen(fae, 'a'), 20); tab(fae, 1, 3); check(until(lambda: seen(fae, 'b'), 10), 'b is on screen')
    key(fae, ord('S'), 3); key(fae, 6000, 1); until(lambda: log().count(' unloaded') >= 2, 20); time.sleep(8); print('     unloaded:', log().count(' unloaded'), flush=True)
    key(fae, 6000, 1); tab(fae, 0, 1); check(until(lambda: log().count(' back in ') >= 3, 25), 'a is back once every page had gone'); fae.shot('group'); print('    ', [x[-70:] for x in log().splitlines() if 'PLUME' in x or 'ERROR' in x][-8:], flush=True); fae.close()


def step_engine():
    fae = start(['a', 'b', 'c']); check(until(lambda: seen(fae, 'a'), 20), 'a is on screen')
    engine = fae.cdp.call('SystemInfo.getProcessInfo')['processInfo']; pid = next(p['id'] for p in engine if p['type'] == 'browser')
    before = log().count('NAVIGATION OK'); k = ctypes.windll.kernel32; k.OpenProcess.restype = W.HANDLE; h = k.OpenProcess(1, False, pid); k.TerminateProcess(W.HANDLE(h), 1); k.CloseHandle(W.HANDLE(h))
    check(until(lambda: log().count('NAVIGATION OK') > before, 25), 'the engine died: a loads again'); fae.shot('engine'); print('    ', [x[-110:] for x in log().splitlines()][-8:], flush=True)
    print('     windows:', [(c, a) for _, c, a in windows(fae.p.pid)][:4], flush=True)
    if any(c == '#32770' for _, c, _ in windows(fae.p.pid)): fae.p.kill(); fae.p.wait(10)
    else: fae.close()


try:
    for step in STEPS: print('--', step, flush=True); globals()['step_' + step]()
finally:
    flowing.set()
    for fae in live:
        if fae.p.poll() is None: fae.p.kill()
print(f'{len(failed)} failed'); sys.exit(1 if failed else 0)
