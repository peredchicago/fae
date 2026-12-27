"""The padlock's menu, « Clear site data… »: py -3.12 tests/ui/site_data_e2e.py <app folder> <work folder>
<app folder> holds a preview build (portable) and is WIPED of its profile files. Needs comtypes (UI Automation).
Local pages under names the engine sends to this PC (app.site.test, other.test). The site's cookies (its own, its parent
domain's, HttpOnly), storage, offline cache and worker go; another site, a sister subdomain and a container stay."""
import http.server, os, shutil, sys, threading, time
from pathlib import Path

import comtypes.client
comtypes.client.GetModule('UIAutomationCore.dll')
from comtypes.gen import UIAutomationClient as UIA

here = Path(__file__).parent; src = (here / 'containers_e2e.py').read_text(encoding='utf-8')
exec(src[:src.index('def state(fae, target):')].replace("'twitch.tv' in t['url']", "'.test:' in t['url'] or 'localhost:' in t['url']").replace('PORT = 9333', 'PORT = 9373')
     .replace("--remote-debugging-port={PORT}'", "--remote-debugging-port={PORT} --host-resolver-rules=\"MAP *.test 127.0.0.1\" --unsafely-treat-insecure-origin-as-secure=http://app.site.test:{server.server_port}'"))
exec(src[src.index('def clean():'):src.index('OUT.mkdir(')])
OUT.mkdir(parents=True, exist_ok=True)
auto = comtypes.client.CreateObject('{ff48dba4-60ef-4201-aa87-54103eef594e}', interface=UIA.IUIAutomation)
menus = (here / 'sound_mute_e2e.py').read_text(encoding='utf-8'); exec(menus[menus.index('def elements(fae):'):menus.index('def panel(')])
hits = []


class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        hits.append((self.headers['Host'].split(':')[0], self.path, self.headers.get('Cookie') or '')); script = self.path == '/sw.js'
        body = b'self.addEventListener("fetch",()=>{})' if script else b'<!doctype html><title>site</title>site'
        self.send_response(200); self.send_header('Content-Type', 'text/javascript' if script else 'text/html'); self.send_header('Content-Length', str(len(body)))
        if self.path == '/set': self.send_header('Set-Cookie', 'secret=1; HttpOnly; Max-Age=99999')
        self.end_headers()
        try: self.wfile.write(body)
        except OSError: pass

    def log_message(self, *a): pass


server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Page); server.daemon_threads = True
threading.Thread(target=server.serve_forever, daemon=True).start(); P = server.server_port
FILL = '''(async()=>{document.cookie='own=1;max-age=99999';if(location.hostname.endsWith('site.test'))document.cookie='parent=1;domain=site.test;max-age=99999';
localStorage.a=1;sessionStorage.a=1;await new Promise(r=>{const q=indexedDB.open('base',1);q.onupgradeneeded=()=>q.result.createObjectStore('s');q.onsuccess=()=>{q.result.close();r()}});
if(window.caches){await (await caches.open('offline')).put('/x',new Response('x'))}if(navigator.serviceWorker)await navigator.serviceWorker.register('/sw.js');return 1})()'''
READ = '''(async()=>JSON.stringify([document.cookie.split('; ').filter(Boolean).sort().join(),localStorage.length,sessionStorage.length,(await indexedDB.databases()).length,
window.caches?(await caches.keys()).length:0,navigator.serviceWorker?(await navigator.serviceWorker.getRegistrations()).length:0]))()'''


def run(fae, target, code):
    fae.js(target, '1'); r = fae.cdp.call('Runtime.evaluate', fae.sessions[target], expression=code, awaitPromise=True, returnByValue=True)
    assert 'exceptionDetails' not in r, r; return r['result'].get('value')


def show(fae, i): return fae.by_tab(i + 1)[i]['targetId']
def point(fae, name):
    e = next((e for i, _, e, h in elements(fae) if i == name), None); return e


def ask(fae, answer, shot=None):
    """The padlock, « Clear site data… », then the button `answer` of the question."""
    lock = point(fae, 'SiteSecurity'); check(lock is not None, 'the padlock is there'); before = {h for h, _, _ in windows(fae.p.pid)}
    r = lock.CurrentBoundingRectangle; q = W.POINT((r.left + r.right) // 2, (r.top + r.bottom) // 2); u.ScreenToClient(fae.window, ctypes.byref(q)); at = (q.y << 16) | (q.x & 0xFFFF)
    u.PostMessageW(fae.window, 0x0201, 1, at); u.PostMessageW(fae.window, 0x0202, 0, at); time.sleep(1.5)
    items = [(n, e, h) for _, n, e, h in elements(fae) if h not in before]; print('     menu:', [n for n, _, _ in items], flush=True)
    if shot: fae.shot(shot + '-bar')
    if shot and items: main, fae.window = fae.window, items[0][2]; fae.shot(shot + '-menu'); fae.window = main
    row = next((e for n, e, _ in items if n.startswith('Clear site data')), None); check(row is not None, 'the row is there')
    invoke(row); time.sleep(1)
    if shot: fae.shot(shot + '-question')
    b = point(fae, answer); check(b is not None, f'the question has {answer}'); invoke(b); time.sleep(4)
    if shot: fae.shot(shot + '-done')


urls = [f'http://app.site.test:{P}/set', f'http://other.test:{P}/set', f'http://sister.site.test:{P}/set', f'http://app.site.test:{P}/set', f'http://localhost:{P}/set']
clean(); (APP / 'ui-language').write_bytes(b'browser-ui-language 1\nlanguage=en\n')
(APP / 'settings').write_bytes(b'browser-settings 1\nconfirm-close-tabs=0\nrestore-tabs=1\nad-block=0\n')
(APP / 'containers').write_bytes(b'fae-containers-1\n2\n1 1 0 "Perso"\n')
quoted = ''.join(f'"{x}"\n' for x in urls); (APP / 'session').write_bytes(f'browser-session-2\n0\n{len(urls)}\n{quoted}0\ncontainers 1 3 1\nkept 5 0 1 2 3 4\n'.encode())
NAMES = ['app', 'other', 'sister', 'app in a container', 'localhost']
fae = Fae()
try:
    fae.wait_pages(1); tabs = [t['targetId'] for t in fae.by_tab(5)]
    for t in tabs: run(fae, t, FILL)
    before = [run(fae, t, READ) for t in tabs]; print('     before:', dict(zip(NAMES, before)), flush=True)
    check(before[0] == '["own=1,parent=1",1,1,1,1,1]', 'the site is filled: 2 cookies it can read, storage, session, base, offline cache, worker')
    fae.shortcut(3010); n = len(hits); ask(fae, 'DialogCancel'); check(run(fae, tabs[0], READ) == before[0] and len(hits) == n, 'cancelled: nothing changes, no reload')
    n = len(hits); ask(fae, 'DialogAccept', shot='site-data'); after = [run(fae, t, READ) for t in tabs]; print('     after:', dict(zip(NAMES, after)), flush=True)
    check(after[0] == '["",0,0,0,0,0]', 'the site has nothing left')
    first = next((h for h in hits[n:] if h[1] == '/set'), None); check(first == ('app.site.test', '/set', ''), f'the page loaded again and sent no cookie, HttpOnly included: {first}')
    check(after[1] == before[1], 'the other site keeps everything'); check(after[3] == before[3], 'the same site in a container keeps everything')
    check(after[2] == before[2].replace(',parent=1', ''), 'the sister subdomain only loses the shared cookie of the parent domain')
    fae.shortcut(3014); ask(fae, 'DialogAccept'); check(run(fae, tabs[4], READ) == '["",0,0,0,0,0]', 'localhost: nothing left')
    fae.shortcut(3013); ask(fae, 'DialogAccept'); check(run(fae, tabs[3], READ) == '["",0,0,0,0,0]', 'in the container: nothing left there'); check(run(fae, tabs[1], READ) == before[1], 'and the other site still has its own')
    print('    ', [x[-60:] for x in (APP / 'prototype.log').read_text(encoding='utf-8', errors='replace').splitlines() if 'SITE DATA' in x], flush=True); fae.close()
finally:
    if fae.p.poll() is None: fae.p.kill()
print(f'{len(failed)} failed'); sys.exit(1 if failed else 0)
