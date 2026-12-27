"""Muted sites and muted tabs: py -3.12 tests/ui/sound_mute_e2e.py <app folder> <work folder> [site|menu]
<app folder> holds a preview build (portable) and is WIPED of its profile files. Needs comtypes (UI Automation).
site: a site muted in the sounds panel stays there, with its button, after a reload, another site and a restart.
menu: « Mute site » and « Mute tab » of the tab's right-click menu, each way, after a reload and a restart."""
import http.server, io, math, os, shutil, struct, sys, threading, time, wave
from pathlib import Path

import comtypes.client
comtypes.client.GetModule('UIAutomationCore.dll')
from comtypes.gen import UIAutomationClient as UIA

src = (Path(__file__).parent / 'containers_e2e.py').read_text(encoding='utf-8')
exec(src[:src.index('def state(fae, target):')].replace("'twitch.tv' in t['url']", "'/sound' in t['url']").replace('PORT = 9333', 'PORT = 9364'))
exec(src[src.index('def clean():'):src.index('OUT.mkdir(')])
OUT.mkdir(parents=True, exist_ok=True)
live = []
STEPS = sys.argv[3:] or ['site', 'menu']
auto = comtypes.client.CreateObject('{ff48dba4-60ef-4201-aa87-54103eef594e}', interface=UIA.IUIAutomation)

tone = io.BytesIO()
with wave.open(tone, 'wb') as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(8000)
    w.writeframes(b''.join(struct.pack('<h', int(9000 * math.sin(i * .35))) for i in range(8000 * 30)))
PAGE = b'<!doctype html><title>Sound page</title><audio id=a loop src=/tone.wav></audio>sound'


class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = tone.getvalue() if self.path == '/tone.wav' else PAGE
        self.send_response(200); self.send_header('Content-Type', 'audio/wav' if self.path == '/tone.wav' else 'text/html')
        self.send_header('Content-Length', str(len(body))); self.end_headers()
        try: self.wfile.write(body)
        except OSError: pass

    def log_message(self, *a): pass


server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Page); threading.Thread(target=server.serve_forever, daemon=True).start()
ONE, TWO = f'http://127.0.0.1:{server.server_port}/sound', f'http://localhost:{server.server_port}/sound'


def elements(fae):
    """(automation id, name, element, window) of everything in this run's windows."""
    out = []
    for h, _, _ in windows(fae.p.pid):
        try: found = auto.ElementFromHandle(h).FindAll(UIA.TreeScope_Descendants, auto.CreateTrueCondition())
        except comtypes.COMError: continue
        for i in range(found.Length):
            e = found.GetElement(i)
            try: out.append((e.CurrentAutomationId or '', e.CurrentName or '', e, h))
            except comtypes.COMError: pass
    return out


def invoke(e):
    for pattern, kind, act in ((UIA.UIA_InvokePatternId, UIA.IUIAutomationInvokePattern, 'Invoke'), (UIA.UIA_TogglePatternId, UIA.IUIAutomationTogglePattern, 'Toggle')):
        p = e.GetCurrentPattern(pattern)
        if p: getattr(p.QueryInterface(kind), act)(); time.sleep(1); return True
    return False


def panel(fae, press=None, shot=None):
    """Opens the sounds panel: its muted-or-not buttons {site: toggle state}; presses one; closes it."""
    fae.shortcut(ord('V')); all_ = elements(fae)
    rows = {i[11:]: e for i, _, e, _ in all_ if i.startswith('Sound.Mute.')}
    states = {}
    for site, e in rows.items():
        p = e.GetCurrentPattern(UIA.UIA_TogglePatternId); states[site] = p.QueryInterface(UIA.IUIAutomationTogglePattern).CurrentToggleState if p else None
    if shot: fae.shot(shot)
    if press: assert invoke(rows[press]), 'the button does nothing'
    fae.shortcut(ord('V')); return states


def button(fae): return any(i == 'SiteAudio' for i, _, _, _ in elements(fae))
def volumes():
    f = APP / 'site-volumes'; return f.read_text(encoding='utf-8').split('\n')[:-1] if f.exists() else []
def lines(): return (APP / 'prototype.log').read_text(encoding='utf-8', errors='replace').splitlines()


def play(fae):
    for t in fae.pages(): fae.js(t['targetId'], 'document.querySelector("#a").play().catch(e=>{window.no=""+e});1', True)
    time.sleep(3)


def level(fae, host='127.0.0.1'):
    """The volume the engine really plays the page at (the page itself reads its own: src/audio-script.h)."""
    t = next(t for t in fae.pages() if host in t['url'])['targetId']; fae.js(t, '1'); s = fae.sessions[t]
    frame = fae.cdp.call('Page.getFrameTree', s)['frameTree']['frame']['id']; world = fae.cdp.call('Page.createIsolatedWorld', s, frameId=frame)['executionContextId']
    return fae.cdp.call('Runtime.evaluate', s, expression='document.querySelector("#a").volume', contextId=world, returnByValue=True)['result'].get('value')


def go(fae, url=None):
    t = fae.pages()[0]['targetId']; fae.js(t, f'location.href="{url}";1' if url else 'location.reload();1'); time.sleep(4); fae.wait_pages(1)


def start(urls=None, volumes='', language='en'):
    if urls:
        clean(); shutil.rmtree(APP / 'sessions', ignore_errors=True)
        (APP / 'site-volumes').write_bytes(volumes.encode()); (APP / 'ui-language').write_bytes(f'browser-ui-language 1\nlanguage={language}\n'.encode())
        (APP / 'settings').write_bytes(b'browser-settings 1\nconfirm-close-tabs=0\nrestore-tabs=1\nautoplay=allowed\n')
        (APP / 'session').write_bytes(('browser-session-2\n0\n%d\n' % len(urls) + ''.join(f'"{x}"\n' for x in urls)).encode())
    fae = Fae(); live.append(fae); fae.wait_pages(1); time.sleep(3); return fae


def menu(fae, choose=None, shot=None):
    """Right-clicks the first tab: the names in its menu; chooses the one called `choose`."""
    e = next(e for i, n, e, h in elements(fae) if i == 'Tab' and h == fae.window)
    r = e.CurrentBoundingRectangle; p = W.POINT((r.left + r.right) // 2, (r.top + r.bottom) // 2); u.ScreenToClient(fae.window, ctypes.byref(p)); at = (p.y << 16) | (p.x & 0xFFFF)
    before = {h for h, _, _ in windows(fae.p.pid)}
    u.PostMessageW(fae.window, 0x0204, 2, at); u.PostMessageW(fae.window, 0x0205, 0, at); time.sleep(1.5)
    items = [(n, e, h) for _, n, e, h in elements(fae) if h not in before]
    if shot and items:
        main, fae.window = fae.window, items[0][2]; fae.shot(shot); fae.window = main
    pick = next((e for n, e, _ in items if choose and n == choose), None)
    if choose: check(pick is not None, f'the menu has « {choose} »')
    if not pick or not invoke(pick):
        if pick: check(False, f'« {choose} » can be invoked')
        for _, _, h in items[:1]: u.PostMessageW(h, 0x0100, 0x1B, 0)
    time.sleep(2); return [n for n, _, _ in items]


def has(names, *wanted): return all(w in names for w in wanted)


SITE = '127.0.0.1'   # nothing is ever heard with --mute-audio (off-screen runs): the site is muted from an earlier run


def step_site():
    fae = start([ONE], f'{SITE}\t0\nelsewhere.example\t0\nhalf.example\t50\n'); play(fae)
    rows = panel(fae, shot='site-panel'); check(SITE in rows, f'muted earlier: listed {rows}'); check('elsewhere.example' in rows, 'a muted site without a tab: listed too'); check('half.example' not in rows, 'a site only turned down, never heard: not listed')
    check(button(fae), 'the toolbar button is there'); check(level(fae) == 0, f'the engine plays it at {level(fae)}')
    go(fae); play(fae); check(SITE in panel(fae), 'after a reload: listed'); check(button(fae), 'after a reload: the button is there'); check(level(fae) == 0, 'after a reload: still muted')
    go(fae, TWO); check(SITE in panel(fae), 'its tab gone to another site: listed'); check(level(fae, 'localhost') == 1, 'the other site is not muted')
    go(fae, ONE); play(fae); check(SITE in panel(fae), 'back: listed'); check(button(fae), 'back: the button is there'); fae.close()
    fae = start(); play(fae); check(SITE in panel(fae), 'after a restart: listed'); check(button(fae), 'after a restart: the button is there'); check(level(fae) == 0, 'after a restart: still muted')
    if SITE in panel(fae):
        panel(fae, press=SITE); check(not any(v.startswith(SITE) for v in volumes()), f'unmuted from the panel: {volumes()}'); check(level(fae) == 1, f'the engine plays it at {level(fae)}')
    fae.close()


def step_menu():
    fae = start([ONE, TWO]); play(fae)
    names = menu(fae, shot='menu'); check(has(names, 'Mute site', 'Mute tab'), f'both rows: {names}')
    menu(fae, 'Mute site'); check(volumes() == [f'{SITE}\t0'], f'site muted and saved: {volumes()}'); check(level(fae) == 0, f'the engine plays it at {level(fae)}')
    check(SITE in panel(fae) and button(fae), 'and the panel has it')
    names = menu(fae); check(has(names, 'Unmute site', 'Mute tab'), 'the site row turns to « Unmute site »')
    menu(fae, 'Mute tab'); check('AUDIO tab mute on engine=1' in str(lines()), 'the engine muted the tab')
    names = menu(fae, shot='menu-muted'); check(has(names, 'Unmute site', 'Unmute tab'), 'both rows turned')
    go(fae); names = menu(fae); check(has(names, 'Unmute site', 'Unmute tab'), 'after a reload: both still muted'); check(level(fae) == 0, 'after a reload: the site is at 0')
    fae.close(); n = len(lines()); fae = start(); play(fae)
    names = menu(fae, shot='menu-restart'); check(has(names, 'Unmute site', 'Unmute tab'), f'after a restart: both still muted: {names}')
    check(str(lines()[n:]).count('AUDIO tab mute on engine=1') == 1, 'after a restart: the engine muted that tab again, and only it')
    menu(fae, 'Unmute tab'); check('AUDIO tab mute off engine=0' in str(lines()[n:]), 'the engine gave the tab its sound back')
    menu(fae, 'Unmute site'); check(volumes() == [], f'site unmuted: {volumes()}'); check(level(fae) == 1, f'the engine plays it at {level(fae)}')
    names = menu(fae); check(has(names, 'Mute site', 'Mute tab'), 'both rows are back'); fae.close(); n = len(lines())
    fae = start(); names = menu(fae); check(has(names, 'Mute site', 'Mute tab'), 'after another restart: nothing muted'); check('AUDIO tab mute on' not in str(lines()[n:]), 'no tab muted by the engine'); fae.close()
    fae = start([ONE], language='fr'); names = menu(fae, shot='menu-fr'); check(has(names, 'Couper le son du site', 'Couper le son de l’onglet'), f'in French: {names}'); fae.close()


try:
    for s in STEPS: print('==', s, flush=True); globals()['step_' + s]()
finally:
    if live and live[-1].p.poll() is None: live[-1].p.kill()
    server.shutdown()
print(f'{len(failed)} failed')
sys.exit(1 if failed else 0)
