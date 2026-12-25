"""Memory of a TEST build by scenario: python memprofile.py <fae.exe> <label> [--idle-min 10]
Starts the build with its own DevTools port, then measures its interface process (fae.exe) and its engine processes
(msedgewebview2.exe children) at: start (one new tab), 1 site, 5 sites, 15 sites, then after the idle wait. Tabs are
opened by the page (window.open with a user gesture: the browser's own new-tab path). Writes build/memprofile-<label>.json
and prints the table; memmap detail of fae.exe at start and with 15 tabs. Only the PIDs it started are stopped.
The test profile's « restore tabs » is turned off for the run (so every run starts from one tab) and put back after.
"""
import asyncio, json, os, subprocess, sys, time, urllib.request
import websockets
sys.path.insert(0, os.path.dirname(__file__))
import memmap

EXE, LABEL = os.path.abspath(sys.argv[1]), sys.argv[2]
IDLE = float(sys.argv[sys.argv.index('--idle-min') + 1]) if '--idle-min' in sys.argv else 10
DIR = os.path.dirname(EXE); ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
CDP = 19335
SITES = ['https://fr.wikipedia.org/wiki/Paris', 'https://example.com/', 'https://github.com/', 'https://developer.mozilla.org/fr/', 'https://www.lemonde.fr/',
         'https://news.ycombinator.com/', 'https://fr.wikipedia.org/wiki/Lyon', 'https://www.rust-lang.org/', 'https://www.python.org/', 'https://www.w3.org/',
         'https://fr.wikipedia.org/wiki/Marseille', 'https://duckduckgo.com/', 'https://www.mozilla.org/fr/', 'https://www.gnu.org/', 'https://fr.wikipedia.org/wiki/Bordeaux']


def ps(cmd): return subprocess.run(['powershell', '-NoProfile', '-Command', cmd], capture_output=True, text=True, creationflags=0x08000000).stdout


def tree(pid):
    """Our fae.exe and every msedgewebview2.exe below it: [(pid, name)]."""
    rows = json.loads(ps("Get-CimInstance Win32_Process | Select-Object ProcessId,ParentProcessId,Name | ConvertTo-Json -Compress") or '[]')
    kids = {}
    for r in rows: kids.setdefault(r['ParentProcessId'], []).append(r)
    out, stack = [(pid, 'fae.exe')], [pid]
    while stack:
        for r in kids.get(stack.pop(), []):
            out.append((r['ProcessId'], r['Name'])); stack.append(r['ProcessId'])
    return out


def measure(pid):
    import ctypes
    k32 = ctypes.windll.kernel32; ui = None; eng = {'n': 0, 'private_mb': 0.0, 'ws_mb': 0.0}
    for p, name in tree(pid):
        h = k32.OpenProcess(0x0400 | 0x0010, False, p)
        if not h: continue
        c = memmap.counters(h); k32.CloseHandle(h)
        if p == pid: ui = c
        elif name.lower() == 'msedgewebview2.exe': eng['n'] += 1; eng['private_mb'] += c['private_mb']; eng['ws_mb'] += c['ws_mb']
    return {'ui': ui, 'engine': eng}


def setting(key, value):
    path = os.path.join(DIR, 'settings'); lines = (open(path, encoding='utf-8').read() if os.path.exists(path) else 'browser-settings 1\n').split('\n'); old = None   # a new profile has no settings yet
    for i, l in enumerate(lines):
        if l.startswith(key + '='): old = l[len(key) + 1:]; lines[i] = key + '=' + value
    if old is None: lines.insert(len(lines) - 1 if lines[-1] == '' else len(lines), key + '=' + value)
    open(path, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines)); return old


async def main():
    old_restore = setting('restore-tabs', '0')
    env = dict(os.environ, WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS='--remote-debugging-port=%d' % CDP)
    proc = subprocess.Popen([EXE], cwd=DIR, env=env); pid = proc.pid; table = []; detail = {}
    try:
        await asyncio.sleep(20)
        m = measure(pid); table.append(('démarrage (1 onglet Calme)', m)); print(table[-1], flush=True)
        detail['start'] = memmap.analyse(pid)
        if '--quick' in sys.argv: raise SystemExit   # start only (the table below is still written)
        page = None
        for _ in range(40):
            try:
                page = next(t for t in json.load(urllib.request.urlopen('http://127.0.0.1:%d/json' % CDP)) if t.get('type') == 'page'); break
            except Exception: await asyncio.sleep(.5)
        async with websockets.connect(page['webSocketDebuggerUrl'], max_size=None) as ws:
            n = [0]
            async def call(method, params):
                n[0] += 1; await ws.send(json.dumps({'id': n[0], 'method': method, 'params': params}))
                while True:
                    r = json.loads(await ws.recv())
                    if r.get('id') == n[0]: return r
            await call('Page.navigate', {'url': SITES[0]}); await asyncio.sleep(12)
            m = measure(pid); table.append(('1 site', m)); print(table[-1], flush=True)
            async def opened(k):
                for url in SITES[k[0]:k[1]]:
                    await call('Runtime.evaluate', {'expression': 'window.open(%s)' % json.dumps(url), 'userGesture': True}); await asyncio.sleep(4)
            await opened((1, 5)); await asyncio.sleep(15)
            m = measure(pid); table.append(('5 sites', m)); print(table[-1], flush=True)
            await opened((5, 15)); await asyncio.sleep(20)
            m = measure(pid); table.append(('15 sites', m)); print(table[-1], flush=True)
            detail['15'] = memmap.analyse(pid)
            await asyncio.sleep(IDLE * 60)
            m = measure(pid); table.append(('15 sites + %g min' % IDLE, m)); print(table[-1], flush=True)
    finally:
        subprocess.run(['taskkill', '/PID', str(pid), '/T', '/F'], capture_output=True)
        if old_restore is not None: setting('restore-tabs', old_restore)
    out = {'label': LABEL, 'table': [(n, m) for n, m in table],
           'detail': {k: {'counters': c, 'kinds': {kk: v for kk, v in kinds.items()}, 'top': sorted([[kk[0], kk[1], v[0], v[1]] for kk, v in files.items()], key=lambda x: -x[3])[:20],
                          'private_allocs': [[a or 0, s] for a, s in priv.most_common(10)]} for k, (c, kinds, files, priv) in detail.items()}}
    json.dump(out, open(os.path.join(ROOT, 'build', 'memprofile-%s.json' % LABEL), 'w', encoding='utf-8'), indent=1)
    print('\n| scénario | fae.exe privé | fae.exe WS | handles | GDI | USER | moteur (n) privé | moteur WS |')
    for name, m in table:
        u, e = m['ui'], m['engine']
        print('| %s | %.0f Mo | %.0f Mo | %d | %d | %d | %d proc. %.0f Mo | %.0f Mo |' % (name, u['private_mb'], u['ws_mb'], u['handles'], u['gdi'], u['user'], e['n'], e['private_mb'], e['ws_mb']))
    for k, (c, kinds, files, priv) in detail.items():
        print('\n[%s] ' % k + ', '.join('%s %.0f/%.0f Mo' % (kk, v[0] / 2**20, v[1] / 2**20) for kk, v in kinds.items()))
        for (kk, nm), (size, ws) in sorted(files.items(), key=lambda x: -x[1][1])[:10]: print('   %-6s %-40s %5.1f / %5.1f Mo' % (kk, nm[:40], size / 2**20, ws / 2**20))
        for a, s in priv.most_common(6): print('   private 0x%012x %6.1f Mo' % (a or 0, s / 2**20))


asyncio.run(main())
