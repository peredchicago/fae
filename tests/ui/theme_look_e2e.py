"""The look, on the real app: py -3.12 tests/ui/theme_look_e2e.py <app folder> <screenshot folder> [none|square|round|inks|light|file|sleep|welcome ...]
<app folder> holds a preview build (portable) and is WIPED of its profile files. Needs comtypes (UI Automation) and Pillow.
none, square, round, inks, light: one fae-theme.json each (none: no file), every surface photographed under it. Two builds'
  « none » folders are compared with --compare <folder> <folder>.
file: unknown keys, wrong values, a file that is no JSON, saved while Fae runs: what applies, what the log says.
sleep: the settings' choice, several marks at once, a setting of an earlier version.   welcome: the first window."""
import http.server, json, os, sys, threading, time
from pathlib import Path


def compare(a, b):
    from PIL import Image, ImageChops
    worst = 0
    for one in sorted(Path(a).glob('*.png')):
        two = Path(b) / one.name
        if not two.exists(): print('only in the first:', one.name); worst = 1; continue
        x, y = Image.open(one).convert('RGB'), Image.open(two).convert('RGB')
        if x.size != y.size: print('DIFF', one.name, x.size, y.size); worst = 1; continue
        d = ImageChops.difference(x, y); box = d.getbbox(); n = sum(1 for p in d.convert('L').tobytes() if p) if box else 0
        print(('same ' if not box else 'DIFF ') + one.name, '' if not box else f'{n} pixels in {box}, at most {max(m for _, m in d.getextrema())}/255')
        worst = worst or bool(box)
    return worst


if sys.argv[1] == '--compare': sys.exit(compare(sys.argv[2], sys.argv[3]))

import comtypes.client
comtypes.client.GetModule('UIAutomationCore.dll')
from comtypes.gen import UIAutomationClient as UIA
from PIL import Image

src = (Path(__file__).parent / 'containers_e2e.py').read_text(encoding='utf-8')
exec(src[:src.index('def state(fae, target):')].replace("'twitch.tv' in t['url']", "'/page' in t['url']").replace('PORT = 9333', 'PORT = 9371'))
exec(src[src.index('def clean():'):src.index('OUT.mkdir(')])
STEPS = sys.argv[3:] or ['none', 'square', 'round', 'inks', 'light', 'file', 'sleep', 'welcome']
auto = comtypes.client.CreateObject('{ff48dba4-60ef-4201-aa87-54103eef594e}', interface=UIA.IUIAutomation)
ROOT_OUT = OUT; FILE = APP / 'fae-theme.json'
CORNERS = lambda n: {'radius': dict.fromkeys(('control', 'field', 'panel', 'popup'), n)}
LOOKS = {
    'none': None, 'square': CORNERS(0), 'round': CORNERS(20),
    'inks': {'colors': {'line': '#00C2FF', 'selected': '#0B6E4F', 'neon': '#F05A8C', 'success': '#8FE3B0', 'warning': '#FFD400', 'info': '#4DA3FF'}},
    'light': {'colors': {'frame': '#DDE3EA', 'active_tab': '#FFFFFF', 'text': '#1B2430', 'accent': '#1F6FEB'}, 'radius': {'control': 6, 'popup': 4}},
}


class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        n = self.path[-1]; body = f'<!doctype html><title>Page {n}</title><body style="background:#fff;font:20px sans-serif"><h1>Page {n}</h1><p>oxyde oxyde</p>'.encode()
        self.send_response(200); self.send_header('Content-Type', 'text/html'); self.send_header('Content-Length', str(len(body))); self.end_headers()
        try: self.wfile.write(body)
        except OSError: pass

    def log_message(self, *a): pass


SERVER = 9372   # fixed: the address is in the pictures
threading.Thread(target=http.server.ThreadingHTTPServer(('127.0.0.1', SERVER), Page).serve_forever, daemon=True).start()
URL = [f'http://127.0.0.1:{SERVER}/page{n}' for n in range(1, 5)]


def lines(): return (APP / 'prototype.log').read_text(encoding='utf-8', errors='replace').splitlines() if (APP / 'prototype.log').exists() else []
def said(text): return [l for l in lines() if text in l]


def elements(fae, id=None):
    out = []
    for h, _, _ in windows(fae.p.pid):
        try: found = auto.ElementFromHandle(h).FindAll(UIA.TreeScope_Descendants, auto.CreateTrueCondition() if id is None else auto.CreatePropertyCondition(UIA.UIA_AutomationIdPropertyId, id))
        except comtypes.COMError: continue
        for i in range(found.Length):
            e = found.GetElement(i)
            try: out.append((e.CurrentAutomationId or '', e.CurrentName or '', e, h))
            except comtypes.COMError: pass
    return out


def invoke(e):
    for pattern, kind, act in ((UIA.UIA_InvokePatternId, UIA.IUIAutomationInvokePattern, 'Invoke'), (UIA.UIA_TogglePatternId, UIA.IUIAutomationTogglePattern, 'Toggle'), (UIA.UIA_SelectionItemPatternId, UIA.IUIAutomationSelectionItemPattern, 'Select')):
        p = e.GetCurrentPattern(pattern)
        if p: getattr(p.QueryInterface(kind), act)(); time.sleep(1.2); return True
    return False


def press(fae, name):
    e = next((e for _, n, e, _ in elements(fae) if n == name), None); check(e is not None, f'« {name} » is there'); return bool(e) and invoke(e)


def shot(fae, name, window=None):
    main = fae.window; fae.window = window or main
    try: fae.shot(name)
    finally: fae.window = main
    bmp = OUT / (name + '.bmp'); Image.open(bmp).convert('RGB').save(OUT / (name + '.png')); bmp.unlink(); return OUT / (name + '.png')


def start(look=None, urls=URL, settings=''):
    clean(); FILE.unlink(missing_ok=True)
    for f in ('home-extras', 'theme'): (APP / f).unlink(missing_ok=True)
    if look: FILE.write_text(json.dumps(look), encoding='utf-8')
    (APP / 'ui-language').write_bytes(b'browser-ui-language 1\nlanguage=en\n')
    (APP / 'settings').write_bytes(('browser-settings 1\nconfirm-close-tabs=0\nrestore-tabs=1\nside-tabs-offered=1\n' + settings).encode())
    if urls: (APP / 'session').write_bytes(('browser-session-2\n0\n%d\n' % len(urls) + ''.join(f'"{x}"\n' for x in urls)).encode())
    fae = Fae(); live.append(fae); u.SetWindowPos(fae.window, 0, 20, 20, 1320, 860, 0x0014)
    if urls: fae.wait_pages(1)
    time.sleep(4); return fae


def popups(fae): return [h for h, _, a in windows(fae.p.pid) if h != fae.window and a > 2000]


def opened(fae, name, command, close=None):
    """What a command opens, photographed: its own window, or the main one when it is drawn there. Closed again."""
    before = set(popups(fae)); fae.shortcut(command); new = [h for h in popups(fae) if h not in before]
    for i, h in enumerate(new[:2]): shot(fae, name + (f'-{i + 1}' if i else ''), h)
    if not new: shot(fae, name)
    if close: fae.shortcut(close)
    else:
        for h in new: u.PostMessageW(h, 0x0100, 0x1B, 0)
    time.sleep(1)


def surfaces(name):
    fae = start(LOOKS[name], settings='sleep-look=0\n')
    shot(fae, '01-window')
    tab = next((e for i, _, e, h in elements(fae, 'Tab') if h == fae.window), None); before = set(popups(fae))
    if tab:
        r = tab.CurrentBoundingRectangle; p = W.POINT((r.left + r.right) // 2, (r.top + r.bottom) // 2); u.ScreenToClient(fae.window, ctypes.byref(p)); at = (p.y << 16) | (p.x & 0xFFFF)
        u.PostMessageW(fae.window, 0x0204, 2, at); u.PostMessageW(fae.window, 0x0205, 0, at); time.sleep(1.5)
        for h in [h for h in popups(fae) if h not in before][:1]: shot(fae, '02-tab-menu', h); u.PostMessageW(h, 0x0100, 0x1B, 0)
        time.sleep(1)
    opened(fae, '03-main-menu', 900); opened(fae, '04-find', 3001); opened(fae, '05-shortcuts', 3054); opened(fae, '06-sounds', ord('V'), ord('V')); opened(fae, '07-history', ord('Y'), ord('Y')); opened(fae, '08-downloads', ord('D'), ord('D'))
    t = fae.pages()[0]['targetId']; fae.js(t, 'location.href="http://127.0.0.1:9374/page";1'); time.sleep(6); shot(fae, '09-error-page')
    fae.shortcut(ord('S')); time.sleep(1); shot(fae, '10-settings')
    for section in ('Appearance', 'Tabs', 'Privacy'):
        e = next((e for i, n, e, _ in elements(fae, 'SettingsSection') if n.startswith(section)), None)
        if e: invoke(e); shot(fae, '11-settings-' + section.lower())
    fae.close(); live.remove(fae)
    # the home page and its widgets
    fae = start(LOOKS[name], urls=None, settings='new-tab-page=calm\n'); fae.close(); live.remove(fae)
    (APP / 'home-extras').write_text('timer=1\npomodoro=1\n'); (APP / 'session').unlink(missing_ok=True)
    for page in ('calm', 'blank'):
        (APP / 'settings').write_bytes(f'browser-settings 1\nconfirm-close-tabs=0\nrestore-tabs=0\nside-tabs-offered=1\nnew-tab-page={page}\n'.encode())
        fae = Fae(); live.append(fae); u.SetWindowPos(fae.window, 0, 20, 20, 1320, 860, 0x0014); time.sleep(8); shot(fae, '12-home-' + page); fae.close(); live.remove(fae)
    check(not said('THEME ignored') and bool(said('personalisation file applied')) == (LOOKS[name] is not None), f'{name}: the file is applied, nothing ignored')


def step_file():
    fae = start(CORNERS(0)); plain = shot(fae, '01-square')
    def save(text): FILE.write_text(text, encoding='utf-8'); time.sleep(3)
    save('{ "colors": { "frame": "#7A1020", "glow": "#112233" }, "radius": { "control": 0, "tab": 3 }, "colours": {} }')
    for key in ('colors.glow', 'radius.tab', 'colours'): check(len(said('THEME ignored, unknown key: ' + key)) == 1, f'the log names « {key} », once')
    red = Image.open(shot(fae, '02-unknown-keys')).convert('RGB'); seen = red.getcolors(1 << 24); check(any(c == (0x7A, 0x10, 0x20) and n > 5000 for n, c in seen), 'the known colour of the same file is on screen')
    save('{ "colors": { "frame": "#104A7A", "accent": "blue" }, "radius": { "panel": 99 } }')
    for key in ('colors.accent', 'radius.panel'): check(len(said('THEME ignored, value not usable: ' + key)) == 1, f'the log names « {key} », once')
    blue = Image.open(shot(fae, '03-wrong-values')).convert('RGB').getcolors(1 << 24); check(any(c == (0x10, 0x4A, 0x7A) and n > 5000 for n, c in blue), 'the usable colour beside a wrong value is on screen')
    for i, h in enumerate(popups(fae)): shot(fae, f'04-toast-{i}', h)
    save('{ "colors": '); check(bool(said('file not applied')), 'no JSON: said'); kept = Image.open(shot(fae, '05-no-json')).convert('RGB').getcolors(1 << 24); check(any(c == (0x10, 0x4A, 0x7A) and n > 5000 for n, c in kept), 'no JSON: the look stays as it was')
    FILE.unlink(); time.sleep(3); shot(fae, '06-file-gone'); fae.close(); live.remove(fae)


def stored(): return next((l.split('=', 1)[1] for l in (APP / 'settings').read_text(encoding='utf-8').splitlines() if l.startswith('sleep-look=')), None)


def step_sleep():
    for digit, name in enumerate(('dimmed', 'greyed', 'struck', 'normal')):
        fae = start(settings=f'sleep-look={digit}\n'); shot(fae, f'01-earlier-setting-{name}'); fae.close(); live.remove(fae)
        check(stored() == str(digit), f'an earlier version\'s « {digit} » ({name}) is kept: {stored()}')
    fae = start(settings='sleep-look=0\n'); fae.shortcut(ord('S')); time.sleep(1)
    invoke(next(e for i, n, e, _ in elements(fae, 'SettingsSection') if n.startswith('Tabs')))
    more = elements(fae, 'SettingsMore')
    if more: invoke(more[0][2])
    time.sleep(1); shot(fae, '02-settings-dimmed')
    for name in ('Greyed out', 'Struck through', 'Dimmed'): press(fae, name)
    time.sleep(2); check(stored() == 'greyed+struck', f'greyed and struck through together: {stored()}'); shot(fae, '03-settings-greyed-struck')
    on = {n: e.GetCurrentPattern(UIA.UIA_TogglePatternId).QueryInterface(UIA.IUIAutomationTogglePattern).CurrentToggleState for _, n, e, _ in elements(fae) if n in ('Dimmed', 'Greyed out', 'Struck through', 'Normal')}
    check(on == {'Dimmed': 0, 'Greyed out': 1, 'Struck through': 1, 'Normal': 0}, f'a screen reader hears it: {on}')
    press(fae, 'Normal'); time.sleep(2); check(stored() == '3', f'Normal alone: {stored()}'); shot(fae, '04-settings-normal')
    press(fae, 'Struck through'); press(fae, 'Greyed out'); time.sleep(2); fae.close(); live.remove(fae)
    check(stored() == 'greyed+struck', f'after closing: {stored()}')
    fae = start(settings='sleep-look=greyed+struck\n'); a = shot(fae, '05-tabs-greyed-struck'); fae.close(); live.remove(fae)
    fae = start({'sleeping': ['greyed', 'struck']}, settings='sleep-look=3\n'); b = shot(fae, '06-tabs-theme-list'); fae.close(); live.remove(fae)
    x, y = (Image.open(p).convert('RGB').crop((0, 0, 1320, 60)) for p in (a, b)); check(x.tobytes() == y.tobytes(), 'the theme\'s list looks as the same setting, and wins over the setting')


def step_welcome():
    for name in ('none', 'square', 'round'):
        clean(); FILE.unlink(missing_ok=True); (APP / 'ui-language').write_bytes(b'browser-ui-language 1\nlanguage=en\n')
        if LOOKS[name]: FILE.write_text(json.dumps(LOOKS[name]), encoding='utf-8')
        p = subprocess.Popen([str(APP / 'fae.exe'), '--onboarding'], cwd=APP)   # before the browser: no DevTools yet
        try:
            time.sleep(8); w = windows(p.pid); check(bool(w) and bool(said('ONBOARDING shown')), f'{name}: the welcome window is up')
            photo = Fae.__new__(Fae); photo.window = w[0][0]; shot(photo, name)
        finally: p.kill(); p.wait(10); time.sleep(3)


live = []
try:
    for step in STEPS:
        OUT = ROOT_OUT / step; OUT.mkdir(parents=True, exist_ok=True); print('----', step, flush=True)
        try: surfaces(step) if step in LOOKS else globals()['step_' + step]()
        except Exception as e: check(False, f'{step}: {type(e).__name__} {e}')
        for f in live[:]: f.p.kill(); f.p.wait(10); live.remove(f); time.sleep(4)
finally:
    for f in live: f.p.kill()
print('FAILED: ' + '; '.join(failed) if failed else 'all passed'); sys.exit(bool(failed))
