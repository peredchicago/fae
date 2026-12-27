"""Extensions, containers and favourites against the real engine:
py -3.12 tests/ui/extensions_e2e.py <app folder> <screenshot folder> [fill|return|containers|closed|icons|favourites ...]
<app folder> holds a preview build (portable) and is WIPED of its profile files. Needs comtypes (UI Automation). One local
extension, one local server; no account, no mouse nor keyboard: DevTools and messages posted to this run's own windows.
fill: a password manager's work (content script in every frame, a question to its worker, a field filled) in the cases
  where the worker has to know which tab is on screen.
containers: added, off, on, new version, restart, « Privé », removed: each container follows, its data kept, one welcome.
icons: setIcon, badge, colours and title, for all tabs and for one, on the toolbar button.
favourites: opened from a container's tab, a new tab is outside it (« Privé » stays private), and « Open in container »."""
import base64, hashlib, http.server, json, os, shutil, sys, threading, time
from pathlib import Path

import comtypes.client
comtypes.client.GetModule('UIAutomationCore.dll')
from comtypes.gen import UIAutomationClient as UIA

src = (Path(__file__).parent / 'containers_e2e.py').read_text(encoding='utf-8')
exec(src[:src.index('def state(fae, target):')].replace("'twitch.tv' in t['url']", "'/page' in t['url']").replace('PORT = 9333', 'PORT = 9366'))
exec(src[src.index('def clean():'):src.index('OUT.mkdir(')])
OUT.mkdir(parents=True, exist_ok=True); live = []; hits = []
STEPS = sys.argv[3:] or ['fill', 'return', 'containers', 'closed', 'icons', 'favourites']
auto = comtypes.client.CreateObject('{ff48dba4-60ef-4201-aa87-54103eef594e}', interface=UIA.IUIAutomation)
KEY = b'fae live test'; ID = ''.join(chr(97 + int(c, 16)) for c in hashlib.sha256(KEY).hexdigest()[:32]); STEPFILE = OUT / 'steps.txt'
BUTTON, SHEET = 5601, 3031   # chrome.h ExtensionButtonBase, main.cpp BookmarksDrawerCommand


class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        hits.append(self.path); port = self.server.server_port
        bare = '&bare' if 'bare' in self.path else ''; frames = f'<iframe src="/frame?same{bare}"></iframe><iframe src="http://localhost:{port}/frame?other{bare}"></iframe>' if self.path.startswith('/page') else ''
        body = f'''<!doctype html><title>{self.path[1:]}</title><link rel=icon href=data:,><script>var got={{}};addEventListener("message",e=>{{if(e.data&&e.data.fae)Object.assign(got[e.data.at]??={{}},e.data.fae)}})</script>
<form><input name=user><input type=password id=p></form>{frames}'''.encode()
        self.send_response(200); self.send_header('Content-Type', 'text/html'); self.send_header('Content-Length', str(len(body))); self.end_headers()
        try: self.wfile.write(body)
        except OSError: pass

    def log_message(self, *a): pass


server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Page); threading.Thread(target=server.serve_forever, daemon=True).start()
SITE = f'http://127.0.0.1:{server.server_port}/'

WORKER = '''const born=chrome.storage.local.get('born').then(async d=>d.born||(await chrome.storage.local.set({born:Math.random()}),(await chrome.storage.local.get('born')).born));
chrome.runtime.onInstalled.addListener(d=>chrome.tabs.create({url:'%swelcome-'+d.reason}));
const active=async()=>(await chrome.tabs.query({active:true,currentWindow:true}))[0];
chrome.runtime.onMessage.addListener((m,s,reply)=>{(async()=>{
 if(m.ask)return{value:'pw',born:await born,version:chrome.runtime.getManifest().version};
 if(m.fill){const t=await active();if(t)await chrome.tabs.sendMessage(t.id,{fill:'filled'}).catch(()=>{});return{to:t&&t.url,right:!!t&&t.id===s.tab.id}}
 if(m.act){const tabId=m.tab?s.tab.id:undefined,c=new OffscreenCanvas(32,32),g=c.getContext('2d');g.fillStyle=m.act.colour||'red';g.fillRect(0,0,32,32);
  if(m.act.colour)await chrome.action.setIcon({tabId,imageData:g.getImageData(0,0,32,32)});if(m.act.path)await chrome.action.setIcon({tabId,path:m.act.path});
  if('text' in m.act)await chrome.action.setBadgeText({tabId,text:m.act.text});if(m.act.back)await chrome.action.setBadgeBackgroundColor({tabId,color:m.act.back});if(m.act.title)await chrome.action.setTitle({tabId,title:m.act.title});return{done:1}}
})().then(reply);return true});'''
CONTENT = '''(async()=>{const at=top===self?'top':location.search.slice(1).split('&')[0],say=d=>top.postMessage({fae:d,at},'*'),d=document.documentElement;
const ready=()=>new Promise(r=>document.readyState==='loading'?addEventListener('DOMContentLoaded',r):r());
chrome.runtime.onMessage.addListener(m=>{if(m.fill){document.querySelector('#p').value=m.fill;say({filled:m.fill})}});
if(top===self)addEventListener('message',async e=>{if(!e.data||!e.data.send)return;const r=await chrome.runtime.sendMessage(e.data.send).catch(x=>({error:''+x}));say({reply:r})});
await ready();const r=await chrome.runtime.sendMessage({ask:1}).catch(x=>({error:''+x}));if(!location.href.includes('bare'))document.querySelector('#p').value=r.value||'';say(r);if(top===self)d.dataset.ext=r.version||r.error})()'''
POPUP = '''(async()=>{const [t]=await chrome.tabs.query({active:true,currentWindow:true});document.title=t?t.url:'none';if(t)await chrome.scripting.executeScript({target:{tabId:t.id},func:()=>{document.documentElement.dataset.popup='here'}});document.body.dataset.done=1})()'''


def package(folder, version):
    shutil.rmtree(folder, ignore_errors=True); (folder / 'js').mkdir(parents=True)
    (folder / 'manifest.json').write_text(json.dumps({'manifest_version': 3, 'key': base64.b64encode(KEY).decode(), 'name': 'Fae live test', 'version': version, 'permissions': ['tabs', 'scripting', 'storage'],
        'host_permissions': ['http://127.0.0.1/*', 'http://localhost/*'], 'background': {'service_worker': 'js/bg.js'}, 'action': {'default_popup': 'popup.html'},
        'content_scripts': [{'matches': ['http://127.0.0.1/*', 'http://localhost/*'], 'js': ['c.js'], 'all_frames': True, 'run_at': 'document_start'}]}))
    (folder / 'js' / 'bg.js').write_text(WORKER % SITE); (folder / 'c.js').write_text(CONTENT)
    (folder / 'popup.html').write_text('<!doctype html><body>popup<script src=popup.js></script>'); (folder / 'popup.js').write_text(POPUP)


def lines(): f = APP / 'prototype.log'; return f.read_text(encoding='utf-8', errors='replace').splitlines() if f.exists() else []
def welcomes(): return [h for h in hits if h.startswith('/welcome')]


def seed(tabs, extension=True, extra='', bookmarks=''):
    """`tabs`: (address, container). The extension is one Fae installed (its folder is Fae's own), pinned."""
    clean(); shutil.rmtree(APP / 'user-extensions', ignore_errors=True); STEPFILE.unlink(missing_ok=True)
    for f in [*APP.glob('extensions-c*'), APP / 'bookmarks']: f.unlink(missing_ok=True)
    (APP / 'containers').write_bytes(b'fae-containers-1\n3\n1 1 0 "Perso"\n2 4 0 "Travail"\n'); (APP / 'ui-language').write_bytes(b'browser-ui-language 1\nlanguage=en\n')
    (APP / 'settings').write_bytes(f'browser-settings 1\nconfirm-close-tabs=0\nrestore-tabs=1\nad-block=0\n{extra}'.encode()); session(tabs)
    if bookmarks: (APP / 'bookmarks').write_bytes(bookmarks.encode())
    folder = APP / 'user-extensions' / 'live-1'
    if extension: package(folder, '1'); (folder.parent / 'installed.txt').write_bytes(f'{ID}\t1\t{folder}\n'.encode())
    return folder


def session(tabs, active=0):
    shutil.rmtree(APP / 'sessions', ignore_errors=True)
    jars = [(i, c) for i, (_, c) in enumerate(tabs) if c]
    text = f'browser-session-2\n{active}\n{len(tabs)}\n' + ''.join(f'"{SITE}{a}"\n' for a, _ in tabs) + '0\n' + (f'containers {len(jars)} ' + ' '.join(f'{i} {c}' for i, c in jars) + '\n' if jars else '')
    (APP / 'session').write_bytes(text.encode())


def start(n=1, **env):
    for k in ('BROWSER_TEST_EXTENSION', 'BROWSER_TEST_PRIVATE_JAR'): os.environ.pop(k, None)
    os.environ.update({'BROWSER_TEST_EXTENSION_STEPS': str(STEPFILE), **env}); fae = Fae(); live.append(fae); fae.wait_pages(n); return fae


def step(text, wait=3): STEPFILE.write_bytes((text + '\n').encode()); time.sleep(wait)
def find(fae, name): return next((p for p in fae.pages() if p['url'].endswith('/' + name)), None)


def until(what, seconds=10):
    end = time.time() + seconds
    while True:
        got = what()
        if got or time.time() > end: return got
        time.sleep(.25)


def reload(fae, page): fae.js(page['targetId'], 'location.reload();1'); time.sleep(1.5)
def ext(fae, page, want=True): return until(lambda: fae.js(page['targetId'], 'document.documentElement.dataset.ext||""'), 8 if want else 1.5)
def born(fae, page): return until(lambda: fae.js(page['targetId'], '(got.top||{}).born||0'), 5)


def ask(fae, page, message, wait=6):
    """The page's content script asks the worker; its answer."""
    fae.js(page['targetId'], f'if(got.top)delete got.top.reply;for(const k in got)delete got[k].filled;postMessage({{send:{json.dumps(message)}}},"*");1')
    return until(lambda: fae.js(page['targetId'], '(got.top||{}).reply'), wait)


def filled(fae, page):
    r = ask(fae, page, {'fill': 1}); time.sleep(.5)
    got = fae.js(page['targetId'], 'Object.keys(got).filter(k=>got[k].filled).sort().join()'); return got == 'other,same,top', f'{got or "nothing"} filled, the worker aimed at {(r or {}).get("to")}'


def elements(fae):
    out = []
    for h, _, _ in windows(fae.p.pid):
        try: found = auto.ElementFromHandle(h).FindAll(UIA.TreeScope_Descendants, auto.CreateTrueCondition())
        except comtypes.COMError: continue
        for i in range(found.Length):
            e = found.GetElement(i)
            try: r = e.CurrentBoundingRectangle; out.append((e.CurrentName or '', h, (r.left + r.right) // 2, (r.top + r.bottom) // 2, r.right - r.left))
            except comtypes.COMError: pass
    return out


def press(fae, name, button='left', keys=0, prefix=False):
    """A click posted to the window that holds the control called `name`."""
    # The main window's tree has the menus' rows too: the smallest window is the one that takes the click.
    e = until(lambda: next((e for e in reversed(elements(fae)) if e[4] > 0 and (e[0].startswith(name) if prefix else e[0] == name)), None), 5)
    if not e: check(False, f'« {name} » is there: {sorted({x[0] for x in elements(fae)})[:60]}'); return False
    p = W.POINT(e[2], e[3]); u.ScreenToClient(e[1], ctypes.byref(p)); at = (p.y << 16) | (p.x & 0xFFFF)
    down, flag = {'left': (0x201, 1), 'right': (0x204, 2), 'middle': (0x207, 16)}[button]
    u.PostMessageW(e[1], 0x200, 0, at); u.PostMessageW(e[1], down, flag | keys, at); u.PostMessageW(e[1], down + 1, keys, at); time.sleep(1.2); return True


def step_fill():
    folder = seed([('page-a', 0), ('page-b', 0)], bookmarks=f'browser-bookmarks 1\n10\t1\tL\t0\tFav\t{SITE}page-fav\nend\t1\n')
    fae = start(1, BROWSER_TEST_EXTENSION=str(folder)); time.sleep(8); fae.close()
    session([('page-a', 0), ('page-b', 0)]); fae = start()
    a = find(fae, 'page-a'); check(ext(fae, a) == '1', 'the first page at start has the extension')
    values = until(lambda: fae.js(a['targetId'], '["top","same","other"].every(k=>got[k]&&got[k].value)&&JSON.stringify(got)'), 8); check(bool(values), f'every frame of it got its answer, the other origin too: {values}')
    print('note', fae.js(a['targetId'], 'document.visibilityState'), flush=True)
    ok, said = filled(fae, a); check(ok, f'one tab: {said}')
    fae.shortcut(3011); b = until(lambda: find(fae, 'page-b')); ext(fae, b); ok, said = filled(fae, b); check(ok, f'a restored tab shown: {said}')
    fae.shortcut(3010); ok, said = filled(fae, a); check(ok, f'back on the first: {said}')
    press(fae, 'Fav', 'middle', prefix=True); until(lambda: find(fae, 'page-fav')); time.sleep(2)
    ok, said = filled(fae, a); check(ok, f'a tab opened behind: {said}')
    if fae.js(a['targetId'], 'document.visibilityState') == 'visible': time.sleep(40); ok, said = filled(fae, a); check(ok, f'and once the worker has slept: {said}')
    fae.close()


def step_return():
    """A tab put to sleep, then one unloaded (« Mode Plume »), shown again. The extension leaves « bare » pages empty: typed text keeps a page."""
    for how, extra, env in (('asleep', 'sleep-minutes=30\n', {'BROWSER_TEST_SLEEP_SECONDS': '6'}), ('unloaded', 'plume=1\n', {'BROWSER_TEST_TAB_GRACE_MS': '3000'})):
        folder = seed([('page-bare', 0)] + [(f'page-{x}', 0) for x in 'bcdef'], extra=extra); fae = start(1, BROWSER_TEST_EXTENSION=str(folder), **env); time.sleep(8); a = find(fae, 'page-bare'); reload(fae, a)
        [fae.shortcut(3011 + i) for i in range(5)]; gone = until(lambda: any(l.rstrip().endswith('tab 1 unloaded') or 'TABS sleeping' in l and how == 'asleep' for l in lines()), 45); check(bool(gone), f'{how}: the first tab is')
        fae.shortcut(3010); time.sleep(2); a = until(lambda: find(fae, 'page-bare')); check(ext(fae, a) == '1', f'{how}, back: the extension is on the page'); ok, said = filled(fae, a); check(ok, f'{how}, back: {said}'); fae.close()
    os.environ.pop('BROWSER_TEST_SLEEP_SECONDS', None)


def everywhere(fae, pages, want, what):
    for p in pages: reload(fae, p)
    got = [ext(fae, p, bool(want)) for p in pages]; check(all(g == want for g in got), f'{what}: {got}')


def step_containers():
    folder = seed([('page-own', 0), ('page-one', 1), ('page-two', 2)]); hits.clear()
    fae = start(); fae.shortcut(3011); one = until(lambda: find(fae, 'page-one')); fae.shortcut(3010); own = find(fae, 'page-own')
    known = folder / 'fae-known.txt'; time.sleep(8); print('known before the install:', known.exists() and known.read_text(), flush=True); known.unlink(missing_ok=True)   # new to the profile: taken off once Fae's own mark, 5 s after the start, is written
    check('fae-worker.js' in (folder / 'manifest.json').read_text(), 'its worker is wrapped')
    step(f'add {folder}', 10); check(welcomes() == ['/welcome-install'], f'one welcome page, the profile\'s own: {welcomes()}')
    fae.shortcut(3010); everywhere(fae, [own, one], '1', 'added: the profile and the open container'); data = [born(fae, own), born(fae, one)]; check(data[0] and data[1] and data[0] != data[1], f'each its own data: {data}')
    step(f'off {ID}'); everywhere(fae, [own, one], '', 'off'); step(f'on {ID}'); everywhere(fae, [own, one], '1', 'on again'); check([born(fae, own), born(fae, one)] == data, 'the data is kept')
    fae.shortcut(3011); before = {p['targetId'] for p in fae.pages()}
    for turn in (one,):
        u.PostMessageW(fae.window, 0x8001, BUTTON, 0)
        pop = until(lambda: next((t for t in fae.cdp.call('Target.getTargets')['targetInfos'] if t['url'].endswith('popup.html')), None), 8)
        check(bool(pop) and pop['browserContextId'] == turn['browserContextId'], 'the popup is in the container'); time.sleep(1.5)
        if pop: check(fae.js(pop['targetId'], 'document.title') == SITE + 'page-one', f'its active tab is the container\'s: {fae.js(pop["targetId"], "document.title")}')
        check(fae.js(turn['targetId'], 'document.documentElement.dataset.popup') == 'here', 'and it works on that page')
    two_folder = folder.parent / 'live-2'; package(two_folder, '2'); fae.shortcut(3010); step(f'add {two_folder}', 10)
    everywhere(fae, [own, one], '2', 'a new version'); check([born(fae, own), born(fae, one)] == data, 'the data is kept')
    fae.shortcut(3012); two = until(lambda: find(fae, 'page-two')); check(ext(fae, two) == '2', 'a container first opened later: there on its first page, not reloaded'); jar2 = born(fae, two)
    print('welcomes', welcomes(), flush=True); check(len([w for w in welcomes() if w == '/welcome-install']) == 1, 'no other welcome page'); fae.shot('containers-two')
    fae.close(); added = [l for l in lines() if 'CONTAINER extension added' in l]; print(*added, sep='\n')
    check(len(added) == 3, f'three installs in all, one per container and version: {len(added)}')
    session([('page-own', 0), ('page-one', 1), ('page-two', 2)], 1); hits.clear(); n = len(lines()); fae = start(1, BROWSER_TEST_PRIVATE_JAR=SITE + 'page-private')
    private = until(lambda: find(fae, 'page-private'), 20); check(bool(private) and ext(fae, private) == '2', 'restart: in « Privé » on its first page')
    fae.shortcut(3011); one = until(lambda: find(fae, 'page-one')); check(ext(fae, one) == '2' and born(fae, one) == data[1], f'restart: in container 1, its data kept: {born(fae, one)}')
    fae.shortcut(3012); two = until(lambda: find(fae, 'page-two')); check(ext(fae, two) == '2' and born(fae, two) == jar2, 'restart: in container 2, its data kept')
    check(not [h for h in hits if h == '/welcome-install'], f'no welcome page, « Privé » included: {welcomes()}')
    step(f'off {ID}'); everywhere(fae, [one, two, private], '', 'off, « Privé » too'); step(f'on {ID}'); everywhere(fae, [one, two, private], '2', 'on, « Privé » too')
    step(f'off {ID}'); fae.close()
    session([('page-one', 1)]); fae = start(); one = find(fae, 'page-one'); check(ext(fae, one, False) == '', 'restart while off, only a container tab open: off'); step(f'on {ID}'); everywhere(fae, [one], '2', 'turned on with only a container tab open')
    check(born(fae, one) == data[1], 'the data is kept'); fae.close(); session([('page-two', 2)]); fae = start(); two = find(fae, 'page-two')
    step(f'remove {ID}', 5); everywhere(fae, [two], '', 'removed'); fae.close()
    session([('page-one', 1)]); fae = start(); one = find(fae, 'page-one'); check(ext(fae, one, False) == '', 'removed while container 1 was closed: gone at its next opening'); fae.close()
    check(not any('CONTAINER extension failed' in l for l in lines()), 'no failure in the log')


def step_closed():
    """A new version placed while a container is closed; the former folder is gone when it opens again."""
    folder = seed([('page-own', 0), ('page-two', 2)]); fae = start(1, BROWSER_TEST_EXTENSION=str(folder)); time.sleep(8); fae.shortcut(3011); two = until(lambda: find(fae, 'page-two')); check(ext(fae, two) == '1', 'there'); jar = born(fae, two); step(f'off {ID}'); fae.close()   # turned off there: the new version comes on
    for version in ('2', '3'):
        session([('page-own', 0)]); fae = start(); time.sleep(3); step(f'on {ID}'); new = folder.parent / f'live-{version}'; package(new, version); step(f'add {new}', 28); fae.close()
        old = folder; folder = new; check(not old.exists(), 'the former folder is gone'); session([('page-two', 2)]); fae = start(); two = find(fae, 'page-two'); found = ext(fae, two); data = born(fae, two)
        check(found == version and data == jar, f'version {version}: there on the first page: {found}, its data kept: {data} {jar} {fae.js(two["targetId"], "JSON.stringify(got)")}')
        if data != jar: reload(fae, two); print('note after a reload:', ext(fae, two), born(fae, two), flush=True)
        fae.close()


def button_name(fae): return next((e[0] for e in elements(fae) if e[0].startswith(('Fae live test', 'T-'))), None)


def step_icons():
    folder = seed([('page-a', 0), ('page-b', 0), ('page-c', 1)]); fae = start(1, BROWSER_TEST_EXTENSION=str(folder)); time.sleep(9)
    a = find(fae, 'page-a'); reload(fae, a); ext(fae, a); check(button_name(fae) == 'Fae live test', f'nothing said: its name alone: {button_name(fae)}'); fae.shot('icons-0')
    def name(want, what): got = until(lambda: button_name(fae) == want, 4); check(bool(got), f'{what}: {button_name(fae)}')
    ask(fae, a, {'act': {'colour': 'green', 'text': 'FR', 'back': '#0055ff', 'title': 'T-all'}}); name('T-all · FR', 'for every tab'); fae.shot('icons-all')
    ask(fae, a, {'act': {'colour': 'orange', 'text': '3', 'title': 'T-a'}, 'tab': 1}); name('T-a · 3', 'for this tab'); fae.shot('icons-tab')
    fae.shortcut(3011); b = until(lambda: find(fae, 'page-b')); name('T-all · FR', 'another tab: the common one'); fae.shot('icons-other')
    ask(fae, b, {'act': {'text': '12345678'}, 'tab': 1}); name('T-all · 12345', 'a long badge is cut'); fae.shot('icons-long')
    fae.shortcut(3010); name('T-a · 3', 'back: this tab\'s own')
    time.sleep(35); ask(fae, a, {'act': {'text': 'zz'}, 'tab': 1}); name('T-a · zz', 'after the worker slept')
    reload(fae, a); name('T-all · FR', 'the tab\'s own is gone with its page'); fae.shot('icons-reloaded')
    fae.shortcut(3012); c = until(lambda: find(fae, 'page-c')); name('Fae live test', 'a container has its own'); time.sleep(3); ask(fae, c, {'act': {'text': 'C1', 'title': 'T-c'}}); name('T-c · C1', 'and says it'); fae.shot('icons-container')
    fae.shortcut(3010); name('T-all · FR', 'back in the profile'); fae.close(); print(*[l for l in lines() if 'EXTENSIONS button' in l], sep='\n')


def step_favourites():
    marks = f'browser-bookmarks 1\n10\t1\tL\t0\tFav\t{SITE}page-fav\n11\t1\tF\t0\tFolder\t\n12\t11\tL\t0\tInside\t{SITE}page-inside\nend\t3\n'
    seed([('page-a', 0), ('page-one', 1)], False, bookmarks=marks); fae = start(1, BROWSER_TEST_PRIVATE_JAR=SITE + 'page-secret'); time.sleep(4); fae.shortcut(3011); one = until(lambda: find(fae, 'page-one')); jar = one['browserContextId']; own = until(lambda: find(fae, 'page-a'))['browserContextId']; check(own != jar, 'the profile and the container are apart')
    def opened(what, act, page, want):
        known = {p['targetId'] for p in fae.pages()}; act(); new = until(lambda: [p for p in fae.pages() if p['targetId'] not in known and p['url'].endswith(page)], 12)
        check(bool(new) and all((p['browserContextId'] == want) for p in new), f'{what}: {["same container" if p["browserContextId"] == jar else "elsewhere" for p in new or []]}'); fae.shortcut(3011)
    opened('middle click on the bar', lambda: press(fae, 'Fav', 'middle', prefix=True), 'page-fav', own)
    opened('Ctrl+click on the bar', lambda: press(fae, 'Fav', 'left', 8, prefix=True), 'page-fav', own)
    opened('Shift+click on the bar', lambda: press(fae, 'Fav', 'left', 4, prefix=True), 'page-fav', own)
    def folder(button, keys=0): press(fae, 'Folder', prefix=True); press(fae, 'Inside', button, keys, prefix=True); [u.PostMessageW(h, 0x100, 0x1B, 0) for h, c, _ in windows(fae.p.pid) if h != fae.window]; time.sleep(.5)
    opened('middle click in a folder', lambda: folder('middle'), 'page-inside', own)
    opened('Ctrl+click in a folder', lambda: folder('left', 8), 'page-inside', own)
    def menu(row): press(fae, 'Fav', 'right', prefix=True); press(fae, row)
    opened('« Open in new tab »', lambda: menu('Open in new tab'), 'page-fav', own)
    def sheet(): fae.shortcut(SHEET); press(fae, 'Inside', 'middle', prefix=True)
    opened('middle click in the favourites sheet', sheet, 'page-inside', own)
    opened('every favourite of a folder', lambda: (press(fae, 'Folder', 'right', prefix=True), press(fae, 'Open 1 bookmark')), 'page-inside', own)
    fae.shortcut(3010 + len(fae.pages())); secret = find(fae, 'page-secret')   # « Privé », the last tab
    if secret:
        for i in range(12):
            fae.shortcut(3010 + i)
            if fae.js(secret['targetId'], 'document.visibilityState') == 'visible': break
        known = {p['targetId'] for p in fae.pages()}; press(fae, 'Fav', 'middle', prefix=True); new = until(lambda: [p for p in fae.pages() if p['targetId'] not in known], 12)
        check(bool(new) and new[0]['browserContextId'] == secret['browserContextId'], '« Privé »: middle click on the bar')
    if 'old' in os.environ.get('FAE_E2E', ''): fae.close(); return
    press(fae, 'Fav', 'right', prefix=True); press(fae, 'Open in container'); fae.shot('favourites-menu'); subs = [e for e in elements(fae) if e[0] in ('No container', 'Perso', 'Travail')]; check(len(subs) >= 3, f'the list: {[e[0] for e in subs]}')
    known = {p['targetId'] for p in fae.pages()}; press(fae, 'Travail'); new = until(lambda: [p for p in fae.pages() if p['targetId'] not in known], 12); check(bool(new) and new[0]['browserContextId'] not in (jar, find(fae, 'page-a')['browserContextId']), 'opened in container 2'); fae.close()


try:
    for s in STEPS: print('==', s, flush=True); globals()['step_' + s]()
finally:
    if live and live[-1].p.poll() is None: live[-1].p.kill()
    server.shutdown()
print(f'{len(failed)} failed')
sys.exit(1 if failed else 0)
