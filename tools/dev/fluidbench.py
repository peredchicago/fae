"""Fluidity bench: py -3.12 fluidbench.py <fae.exe> <scenario> <on|off> [--extra "ARGS"] [--label L] [--secs N]
Starts the TEST build (restore-tabs off: one « ASCII » home tab; « plume » as asked, so the engine starts with or without
the Plume arguments), its window at 0,0 1280x820 and topmost (a covered window draws nothing: native occlusion), then:
  home      the home page alone: time between frames DRAWN by the page (its WebGL draw call) and between
            requestAnimationFrame callbacks, at rest (15 s), with the pointer moving (10 s, « Lanterne »), after a click
            (5 s, the little fairy); CPU of the whole tree (% of one core) at rest.
  home-yt   YouTube 4K 60 playing in the first tab, then Ctrl+T: the same on the new home tab (YouTube behind it).
  video     YouTube 4K 60 in front: getVideoPlaybackQuality() over --secs (60) s, dropped / total frames, resolution.
  scroll    a long Wikipédia page then lemonde.fr: synthesized smooth scroll gestures (CDP), time between frames.
  switch    5 tabs (Wikipédia Lyon, example.com, Wikipédia Paris, Marseille, example.org), then back to some of them
            (live, asleep or unloaded by Plume): ms from the posted « select tab » to the page's first frame, read by the
            page itself (visibilitychange then two frames; a reloaded page: its first contentful paint), so
            the bench's own round trips (~100 ms, counted before) no longer count.
  retour    4 tabs (Wikipédia Lyon, example.com, w3.org, news.ycombinator.com): 8 returns to the tab just left, then 8
            to the tab left longest ago (unloaded under Plume, with 2 others left since): medians, and for a reload when
            the navigation started, the first paint, the page in place (Fae's log), DOM ready and load.
Each frame line: n, p50 / p95 / p99 / max (ms), frames over 20 ms, frames per second. Writes build/m10-tests/fluid-<scenario>-<on|off>[-label].json.
Settings are put back; only the PIDs it started are stopped.
"""
import asyncio, ctypes, ctypes.wintypes as wt, json, os, re, subprocess, sys, time, urllib.request
import websockets
sys.path.insert(0, os.path.dirname(__file__))
import memmap

EXE, SCEN, MODE = os.path.abspath(sys.argv[1]), sys.argv[2], sys.argv[3]
opt = lambda k, d=None: sys.argv[sys.argv.index(k) + 1] if k in sys.argv else d
EXTRA, LABEL, SECS = opt('--extra', ''), opt('--label', ''), float(opt('--secs', '60'))
DIR = os.path.dirname(EXE); ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
CDP = 19338
u32, k32 = ctypes.windll.user32, ctypes.windll.kernel32
u32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
SHORTCUT, SELECT_TAB = 0x8000 + 1, 3010
YT = 'https://www.youtube.com/watch?v=aqz-KE-bpKQ'   # Big Buck Bunny, 4K 60 fps
OUT = {'scenario': SCEN, 'mode': MODE, 'extra': EXTRA, 'rows': []}


def say(k, v): OUT['rows'].append((k, v)); print('%-62s %s' % (k, v), flush=True)
def ps(cmd): return subprocess.run(['powershell', '-NoProfile', '-Command', cmd], capture_output=True, text=True, encoding='utf-8', errors='replace', creationflags=0x08000000).stdout


def tree(pid):
    rows = json.loads(ps("Get-CimInstance Win32_Process | Select-Object ProcessId,ParentProcessId,Name,CommandLine | ConvertTo-Json -Compress") or '[]', strict=False)
    kids = {}
    for r in rows: kids.setdefault(r['ParentProcessId'], []).append(r)
    out, stack = [(pid, os.path.basename(EXE), os.path.basename(EXE))], [pid]
    while stack:
        for r in kids.get(stack.pop(), []):
            cl = r.get('CommandLine') or ''; m = re.search(r'--type=([a-z-]+)', cl); sub = re.search(r'--utility-sub-type=([A-Za-z.]+)', cl)
            out.append((r['ProcessId'], r['Name'], (m.group(1) if m else 'browser') + ('/' + sub.group(1).split('.')[-1] if sub else '') + (' ext' if '--extension-process' in cl else '')))
            stack.append(r['ProcessId'])
    return out


class FT(ctypes.Structure): _fields_ = [('lo', wt.DWORD), ('hi', wt.DWORD)]
def cpu_of(p):
    h = k32.OpenProcess(0x1000, False, p)
    if not h: return 0.0
    a, b, c, d = FT(), FT(), FT(), FT(); ok = k32.GetProcessTimes(h, ctypes.byref(a), ctypes.byref(b), ctypes.byref(c), ctypes.byref(d)); k32.CloseHandle(h)
    return ((c.hi << 32 | c.lo) + (d.hi << 32 | d.lo)) / 1e7 if ok else 0.0


class CPU:
    """% of one core between start() and stop(), the whole tree then per process kind."""
    def __init__(self, pid): self.procs = tree(pid)
    def start(self): self.a = {p: cpu_of(p) for p, _, _ in self.procs}; self.t = time.perf_counter()
    def stop(self):
        s = time.perf_counter() - self.t; kinds = {}
        for p, _, kind in self.procs: kinds[kind] = kinds.get(kind, 0) + 100 * max(0.0, cpu_of(p) - self.a[p]) / s
        return '%.1f  (%s)' % (sum(kinds.values()), ', '.join('%s %.1f' % kv for kv in sorted(kinds.items(), key=lambda kv: -kv[1]) if kv[1] >= 0.5))


def memory(pid):
    out, procs = {'total': 0.0}, []
    for p, name, kind in tree(pid):
        h = k32.OpenProcess(0x0400 | 0x0010, False, p)
        if not h: continue
        mb = memmap.counters(h)['private_mb']; k32.CloseHandle(h); out['total'] += mb; procs.append('%s %.0f' % (kind, mb))
    out['total'] = round(out['total']); out['procs'] = sorted(procs, key=lambda x: -float(x.rsplit(' ', 1)[1])); return out


def setting(key, value):
    path = os.path.join(DIR, 'settings'); lines = (open(path, encoding='utf-8').read() if os.path.exists(path) else 'browser-settings 1\n').split('\n'); old = None   # a new profile has no settings yet
    for i, l in enumerate(lines):
        if l.startswith(key + '='): old = l[len(key) + 1:]; lines[i] = key + '=' + value
    if old is None: lines.insert(len(lines) - 1 if lines and lines[-1] == '' else len(lines), key + '=' + value)
    open(path, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines)); return old


def engines():
    """PIDs of the engine still holding this build's profile (one started with other arguments cannot join it: the page
    never came, « accueil trouve False », when a run followed another too closely)."""
    out = ps("Get-CimInstance Win32_Process -Filter \"Name='msedgewebview2.exe'\" | Select-Object ProcessId,CommandLine | ConvertTo-Json -Compress")
    rows = json.loads(out or '[]', strict=False); rows = rows if isinstance(rows, list) else [rows]
    return [r['ProcessId'] for r in rows if DIR.lower() in (r.get('CommandLine') or '').lower()]


def main_window(pid):
    found = []
    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def each(hwnd, _):
        p = wt.DWORD(); u32.GetWindowThreadProcessId(hwnd, ctypes.byref(p))
        if p.value == pid and u32.IsWindowVisible(hwnd) and not u32.GetWindow(hwnd, 4):
            r = wt.RECT(); u32.GetWindowRect(hwnd, ctypes.byref(r)); found.append(((r.right - r.left) * (r.bottom - r.top), hwnd))
        return True
    u32.EnumWindows(each, 0)
    return max(found)[1] if found else 0


def front(hwnd):
    """The test window in the foreground, as when someone uses it: a window left behind the foreground one gets its frames
    throttled by Windows (measured: rAF gaps of ~700 ms every ~870 ms, the old page as the new). SetForegroundWindow alone
    is refused while another program holds the foreground: joined to its input thread first."""
    fg = u32.GetForegroundWindow(); me = k32.GetCurrentThreadId(); other = u32.GetWindowThreadProcessId(fg, None)
    if other and other != me: u32.AttachThreadInput(me, other, True)
    u32.BringWindowToTop(hwnd); u32.SetForegroundWindow(hwnd)
    if other and other != me: u32.AttachThreadInput(me, other, False)
    return u32.GetForegroundWindow() == hwnd


def targets():
    try: return [t for t in json.load(urllib.request.urlopen('http://127.0.0.1:%d/json' % CDP, timeout=5)) if t.get('type') == 'page']
    except Exception: return []


def log_lines():
    try: return open(os.path.join(DIR, 'prototype.log'), encoding='utf-8', errors='replace').read().splitlines()
    except OSError: return []


class S:
    """One CDP connection to a page."""
    def __init__(self, target): self.target, self.n = target, 0
    async def __aenter__(self): self.ws = await websockets.connect(self.target['webSocketDebuggerUrl'], max_size=None); return self
    async def __aexit__(self, *a): await self.ws.close()
    async def send(self, method, params=None, wait=True):
        self.n += 1; me = self.n; await self.ws.send(json.dumps({'id': me, 'method': method, 'params': params or {}}))
        while wait:
            r = json.loads(await self.ws.recv())
            if r.get('id') == me: return r.get('result', {})
    async def ev(self, expr, gesture=True):
        r = await self.send('Runtime.evaluate', {'expression': expr, 'userGesture': gesture, 'awaitPromise': True, 'returnByValue': True}); return r.get('result', {}).get('value')


async def ev(target, expr, gesture=True):
    try:
        async with S(target) as s: return await asyncio.wait_for(s.ev(expr, gesture), 15)
    except Exception as e: return 'error ' + type(e).__name__


# Frame recorder: rAF callbacks, and the page's own drawn frames (the home's WebGL draw / 2D putImageData).
REC = r"""(()=>{if(!window.__ft){const ft=window.__ft={raf:[],draw:[]};let l=0;const loop=t=>{if(l)ft.raf.push(t-l);l=t;requestAnimationFrame(loop)};requestAnimationFrame(loop);
let ld=0;const hook=(P,m)=>{if(!P)return;const o=P[m];P[m]=function(...a){const t=performance.now();if(ld&&t-ld>0.5)ft.draw.push(t-ld);ld=t;return o.apply(this,a)}};
hook(window.WebGL2RenderingContext&&WebGL2RenderingContext.prototype,'drawArraysInstanced');hook(CanvasRenderingContext2D.prototype,'putImageData')}
window.__ft.raf=[];window.__ft.draw=[];return 1})()"""


def stats(xs):
    if not xs: return 'aucune image'
    s = sorted(xs); q = lambda p: s[min(len(s) - 1, int(p * len(s)))]
    return 'n=%d  p50 %.1f / p95 %.1f / p99 %.1f / max %.1f ms  >20ms: %d  (%.0f i/s)' % (len(s), q(.5), q(.95), q(.99), s[-1], sum(1 for x in s if x > 20), 1000 * len(s) / max(1, sum(s)))


async def frames(t, secs, label, during=None):
    async with S(t) as s:
        await s.ev(REC)
        if during: await during(s)
        else: await asyncio.sleep(secs)
        ft = await s.ev('window.__ft')
    OUT.setdefault('raw', {})[label] = ft
    say(label + ' : images dessinees', stats(ft['draw'])); say(label + ' : rAF', stats(ft['raf']))
    return ft


async def home_target(wait=40, skip=()):
    end = time.time() + wait
    while time.time() < end:
        for t in targets():
            if t['id'] in skip or not (t['url'] == 'about:blank' or t['url'].startswith('data:text/html')): continue
            if await ev(t, "!!document.getElementById('champ')", False) is True: return t
        await asyncio.sleep(.3)
    return None


async def youtube(t, quality='hd2160'):
    """Consent refused, the video playing with a gesture, 4K asked; returns the target and what plays."""
    v = None
    for _ in range(12):
        t = next((x for x in targets() if 'youtube' in x['url']), t)
        v = await ev(t, "(()=>{const b=[...document.querySelectorAll('button')].find(b=>b.offsetParent&&/tout refuser|reject all/i.test((b.textContent||'')+' '+(b.getAttribute('aria-label')||'')));if(b){b.click();return 'consent'}"
                        "const v=document.querySelector('video');if(!v)return 'novideo';const p=document.getElementById('movie_player');"
                        "try{p.setPlaybackQualityRange('%s','%s');p.setPlaybackQuality('%s')}catch(e){}v.muted=false;v.play();return v.paused?'paused':'playing '+v.currentTime.toFixed(1)})()" % (quality, quality, quality))
        if isinstance(v, str) and v.startswith('playing') and float(v.split()[1]) > 3: break
        await asyncio.sleep(4)
    await asyncio.sleep(8)   # the 4K stream replaces the first one
    return t, await ev(t, "(()=>{const v=document.querySelector('video'),p=document.getElementById('movie_player');return v.videoWidth+'x'+v.videoHeight+' '+(p&&p.getPlaybackQuality?p.getPlaybackQuality():'')+' '+(v.paused?'paused':'playing')})()")


QUALITY = "(()=>{const q=document.querySelector('video').getVideoPlaybackQuality();return [q.droppedVideoFrames,q.totalVideoFrames]})()"


async def move_pointer(s, secs):
    end = time.time() + secs; k = 0
    while time.time() < end:
        x = 300 + 500 * abs(((k * 7) % 200) / 100 - 1); y = 250 + 250 * abs(((k * 3) % 200) / 100 - 1); k += 1
        await s.send('Input.dispatchMouseEvent', {'type': 'mouseMoved', 'x': x, 'y': y}); await asyncio.sleep(1 / 60)


async def run():
    old = {k: setting(k, v) for k, v in (('restore-tabs', '0'), ('plume', '1' if MODE == 'on' else '0'), ('new-tab-page', 'blank'), ('reduce-motion', '0'), ('youtube-cap', '0'))}   # the limit off: the quality asked below is the one measured
    # A window covered by another one draws nothing (native occlusion): off, as asciihome.py's « cpu » bench (merged by Fae into
    # its own --disable-features list).
    env = dict(os.environ, WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS=('--remote-debugging-port=%d --disable-features=CalculateNativeWinOcclusion %s' % (CDP, EXTRA)).strip())
    pid, start_log = 0, len(log_lines())
    try:
        for attempt in (1, 2):
            for _ in range(30):
                if not engines(): break
                time.sleep(.5)
            pid = subprocess.Popen([EXE], cwd=DIR, env=env).pid
            hwnd = 0
            for _ in range(60):
                hwnd = main_window(pid)
                if hwnd: break
                time.sleep(.5)
            u32.ShowWindow(hwnd, 9); u32.SetWindowPos(hwnd, -1 if not os.environ.get("NOTOP") else 0, 0, 0, 1280, 820, 0); front(hwnd)   # HWND_TOPMOST
            t = await home_target(20)
            if t or attempt == 2: break
            say('moteur absent, second essai', len(tree(pid))); subprocess.run(['taskkill', '/PID', str(pid), '/T', '/F'], capture_output=True); time.sleep(3)
        if not t: raise SystemExit('accueil introuvable : mesure abandonnee')
        say('accueil trouve', bool(t)); say('fenetre au premier plan', front(hwnd))
        await asyncio.sleep(25)   # the ad blocker's start-up work (~20 s)
        if SCEN == 'diag':   # where the long gaps fall: rAF gaps over 50 ms (at ms since start) and long tasks of the page
            if os.environ.get('DIAGURL'): await ev(t, 'location.href=%s' % json.dumps(os.environ['DIAGURL'])); await asyncio.sleep(5); t = next((x for x in targets() if x['id'] == t['id']), t)
            if os.environ.get('DIAGGL'): await ev(t, "(()=>{const c=document.body.appendChild(document.createElement('canvas'));c.width=1200;c.height=700;const g=c.getContext('webgl2');const f=x=>{g.clearColor((x/1000)%1,.2,.3,1);g.clear(g.COLOR_BUFFER_BIT);requestAnimationFrame(f)};requestAnimationFrame(f);return 1})()")
            async with S(t) as s:
                await s.ev("(()=>{window.__d={gap:[],long:[],t0:performance.now()};let l=0;const f=x=>{if(l&&x-l>50)__d.gap.push([Math.round(l-__d.t0),Math.round(x-l)]);l=x;requestAnimationFrame(f)};requestAnimationFrame(f);"
                           "new PerformanceObserver(o=>{for(const e of o.getEntries())__d.long.push([Math.round(e.startTime-__d.t0),Math.round(e.duration)])}).observe({entryTypes:['longtask']});return 1})()")
                class PT(ctypes.Structure): _fields_ = [('ver', wt.ULONG), ('mask', wt.ULONG), ('state', wt.ULONG)]
                info = []
                for p_, name, kind in tree(pid):
                    h = k32.OpenProcess(0x1000 | 0x0200, False, p_); x = PT(1, 0, 0)
                    if not h: continue
                    k32.GetProcessInformation(h, 4, ctypes.byref(x), ctypes.sizeof(x)); info.append('%s prio=%x eco=%d/%d' % (kind, k32.GetPriorityClass(h), x.mask, x.state))
                    if os.environ.get('NOECO'): y = PT(1, 1 | 4, 0); k32.SetProcessInformation(h, 4, ctypes.byref(y), ctypes.sizeof(y))   # execution speed + timer resolution: never throttled
                    k32.CloseHandle(h)
                say('priorite / EcoQoS (masque/etat)', info)
                import threading
                slow, stop = [], [False]
                kids = []
                cb = ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
                def each(h, _):
                    name = ctypes.create_unicode_buffer(64); u32.GetClassNameW(h, name, 64); q = wt.DWORD(); u32.GetWindowThreadProcessId(h, ctypes.byref(q))
                    if q.value != pid and u32.IsWindowVisible(h): kids.append((h, name.value))
                    return True
                u32.EnumChildWindows(hwnd, cb(each), 0); say('fenetres du moteur dans Fae', [k[1] for k in kids])
                if os.environ.get('NOCORNER'):
                    hid = []
                    def corner(h, _):
                        name = ctypes.create_unicode_buffer(64); u32.GetClassNameW(h, name, 64)
                        if name.value == 'BrowserPageCorner' and u32.IsWindowVisible(h): u32.ShowWindow(h, 0); hid.append(h)
                        return True
                    u32.EnumChildWindows(hwnd, cb(corner), 0); say('coins de page caches', len(hid))
                def ping(w, out):   # is this window's thread answering? (WM_NULL, SendMessageTimeout)
                    t0 = time.perf_counter()
                    while not stop[0]:
                        a = time.perf_counter(); r = wt.DWORD(); u32.SendMessageTimeoutW(w, 0, 0, 0, 0x0002, 3000, ctypes.byref(r)); d = time.perf_counter() - a
                        if d > 0.05: out.append([round((a - t0) * 1000), round(d * 1000)])
                        time.sleep(.01)
                eng = []
                ths = [threading.Thread(target=ping, args=(hwnd, slow))] + ([threading.Thread(target=ping, args=(kids[0][0], eng))] if kids else [])
                for th in ths: th.start()
                c = CPU(pid); c.start(); await asyncio.sleep(15); say('CPU', c.stop()); stop[0] = True
                for th in ths: th.join()
                say('fenetre de Fae lente a repondre [debut, ms]', slow); say('fenetre du moteur lente a repondre [debut, ms]', eng)
                say('trous rAF > 50 ms [debut, duree]', await s.ev('__d.gap')); say('taches longues [debut, duree]', await s.ev('__d.long'))
                say('page', await s.ev("location.href.slice(0,40)"))
        elif SCEN == 'args':   # do the engine arguments act? the JS heap limit seen by a page; the features as the engine reports them
            await ev(t, "location.href='https://example.com/'"); await asyncio.sleep(5); t = next((x for x in targets() if x['id'] == t['id']), t)
            say('limite du tas JS (Mo, performance.memory)', await ev(t, "Math.round(performance.memory.jsHeapSizeLimit/1048576)"))
            say('correcteur : textarea.spellcheck', await ev(t, "document.createElement('textarea').spellcheck"))
            ver = json.load(urllib.request.urlopen('http://127.0.0.1:%d/json/version' % CDP, timeout=5))
            async with websockets.connect(ver['webSocketDebuggerUrl'], max_size=None) as ws:
                n = 0; res = {}
                for f in ('BackForwardCache', 'Prerender2', 'NoStatePrefetch', 'SpeculationRulesPrefetchFuture', 'msEdgeTranslate', 'Translate', 'SpellCheckService', 'msSpellCheck', 'CalculateNativeWinOcclusion'):
                    n += 1; await ws.send(json.dumps({'id': n, 'method': 'SystemInfo.getFeatureState', 'params': {'featureState': f}}))
                    while True:
                        r = json.loads(await ws.recv())
                        if r.get('id') == n: res[f] = r.get('result', {}).get('featureEnabled', r.get('error', {}).get('message')); break
                say('fonctionnalites du moteur (activee ?)', res)
            say('ligne de commande du moteur (processus browser)', [re.sub(r'--(user-data-dir|field-trial-handle|mojo|metrics|webview-exe)[^ ]*', '', c)[:600] for c in [json.loads(ps("Get-CimInstance Win32_Process -Filter \"Name='msedgewebview2.exe'\" | ?{$_.CommandLine -notmatch '--type='} | Select-Object -ExpandProperty CommandLine | ConvertTo-Json") or '[]')] for c in ([c] if isinstance(c, str) else c)])
        elif SCEN == 'inv':   # fixed costs: every engine target (extensions, workers), memory per process, fae.exe in detail
            try: say('cibles du moteur', [(x['type'], x['url'][:70]) for x in json.load(urllib.request.urlopen('http://127.0.0.1:%d/json' % CDP, timeout=5))])
            except Exception as e: say('cibles du moteur', str(e))
            say('memoire', memory(pid)); c, kinds, files, priv = memmap.analyse(pid)
            say('fae.exe par type (Mo engage / residant)', {k: (round(v[0] / 1048576), round(v[1] / 1048576)) for k, v in kinds.items()})
            say('fae.exe, plus gros fichiers (Mo residant)', [(n, round(v[1] / 1048576, 1)) for (k, n), v in sorted(files.items(), key=lambda x: -x[1][1])[:8]])
            say('fae.exe, plus grosses allocations privees (Mo)', [round(v / 1048576, 1) for a, v in priv.most_common(10)])
        elif SCEN == 'home':
            await frames(t, 15, 'accueil au repos')
            c = CPU(pid); c.start(); await asyncio.sleep(12); say('CPU arbre entier, accueil au repos (% d un coeur)', c.stop())
            await frames(t, 10, 'accueil, pointeur en mouvement', lambda s: move_pointer(s, 10))
            async def click(s):
                await s.send('Input.dispatchMouseEvent', {'type': 'mousePressed', 'x': 640, 'y': 300, 'button': 'left', 'clickCount': 1})
                await s.send('Input.dispatchMouseEvent', {'type': 'mouseReleased', 'x': 640, 'y': 300, 'button': 'left', 'clickCount': 1}); await asyncio.sleep(5)
            await frames(t, 5, 'accueil, clic (petite fee)', click)
            say('memoire', memory(pid))
        elif SCEN == 'home-yt':
            await ev(t, 'location.href=%s' % json.dumps(YT)); await asyncio.sleep(6)
            y, what = await youtube(t); say('YouTube', what)
            u32.PostMessageW(hwnd, SHORTCUT, ord('T'), 0); h = await home_target(20, skip={y['id']}); await asyncio.sleep(8)
            say('YouTube derriere : joue encore', await ev(y, "(()=>{const v=document.querySelector('video');return (v.paused?'paused ':'playing ')+v.currentTime.toFixed(1)})()", False))
            await frames(h, 15, 'accueil + YouTube derriere, au repos')
            c = CPU(pid); c.start(); await asyncio.sleep(12); say('CPU arbre entier (% d un coeur)', c.stop())
            await frames(h, 10, 'accueil + YouTube derriere, pointeur', lambda s: move_pointer(s, 10))
            say('memoire', memory(pid))
            say('processus de rendu', [p for p in memory(pid)['procs'] if p.startswith('renderer')])
        elif SCEN == 'video':   # --quality hd1080: the same video in 1080p 60
            await ev(t, 'location.href=%s' % json.dumps(YT)); await asyncio.sleep(6)
            y, what = await youtube(t, opt('--quality', 'hd2160')); say('YouTube', what)
            props = {}
            try:   # the decoder in use (hardware: D3D11VideoDecoder / MojoVideoDecoder; software: Dav1d, Vpx, FFmpeg)
                async with websockets.connect(y['webSocketDebuggerUrl'], max_size=None) as ws:
                    await ws.send(json.dumps({'id': 1, 'method': 'Media.enable'})); end = time.time() + 4
                    while time.time() < end:
                        try: m = json.loads(await asyncio.wait_for(ws.recv(), 1))
                        except asyncio.TimeoutError: continue
                        if m.get('method') == 'Media.playerPropertiesChanged':
                            for pr in m['params']['properties']: props[pr['name']] = pr['value']
            except Exception as e: props['error'] = str(e)
            say('decodeur video', {k: v for k, v in props.items() if 'ecoder' in k or k in ('kVideoPlaybackRoughness', 'kIsPlatformVideoDecoder', 'kVideoTracks', 'error')})
            a = await ev(y, QUALITY); c = CPU(pid); c.start(); await asyncio.sleep(SECS); cpu = c.stop(); b = await ev(y, QUALITY)
            say('images perdues / affichees sur %g s' % SECS, '%d / %d' % (b[0] - a[0], b[1] - a[1]) if isinstance(a, list) and isinstance(b, list) else (a, b))
            say('CPU arbre entier pendant la video', cpu)
            say('YouTube a la fin', await ev(y, "(()=>{const v=document.querySelector('video');return v.videoWidth+'x'+v.videoHeight+' '+v.currentTime.toFixed(1)})()"))
            say('YouTube : tas JS (Mo) / secondes en tampon', await ev(y, "(()=>{const v=document.querySelector('video'),b=v.buffered;return [Math.round(performance.memory.usedJSHeapSize/1048576),Math.round(performance.memory.totalJSHeapSize/1048576),b.length?Math.round(b.end(b.length-1)-v.currentTime):0]})()"))
            say('memoire (1 onglet, YouTube 4K)', memory(pid))
        elif SCEN == 'scroll':
            for url in ('https://fr.wikipedia.org/wiki/France', 'https://www.lemonde.fr/'):
                await ev(t, 'location.href=%s' % json.dumps(url)); await asyncio.sleep(10)
                t = next((x for x in targets() if x['id'] == t['id']), t)
                async def gesture(s):
                    for d in (-3000, 3000, -3000):
                        await s.send('Input.synthesizeScrollGesture', {'x': 640, 'y': 400, 'yDistance': d, 'speed': 2500, 'gestureSourceType': 'mouse'})
                await frames(t, 0, 'defilement ' + url.split('/')[2], gesture)
        elif SCEN == 'switch':
            MARK = "(()=>{if(window.__m12)return 1;window.__m12=1;const f=()=>{if(!document.hidden)requestAnimationFrame(()=>requestAnimationFrame(()=>{window.__shown=Date.now()}))};document.addEventListener('visibilitychange',f);return 1})()"
            async def mark(part):   # only ever the page on screen: a sleeping page does not answer
                p = next((x for x in targets() if part in x['url']), None); return await ev(p, MARK, False) if p else None
            await ev(t, "location.href='https://fr.wikipedia.org/wiki/Lyon'"); await asyncio.sleep(4); await mark('Lyon'); front_part = ['example.org']; opener = 'Lyon'
            for url in ('https://example.com/', 'https://fr.wikipedia.org/wiki/Paris', 'https://fr.wikipedia.org/wiki/Marseille', 'https://example.org/'):
                await ev(next((x for x in targets() if opener in x['url']), t), 'window.open(%s),1' % json.dumps(url)); await asyncio.sleep(4); opener = url[8:]; await mark(opener)
            async def back_to(idx, part, label):
                await mark(front_part[0]); front_part[0] = part      # the tab being left: watched for its return
                n0 = len(log_lines()); t0 = time.time() * 1000; u32.PostMessageW(hwnd, SHORTCUT, SELECT_TAB + idx, 0); await asyncio.sleep(3.5)
                lines = log_lines()[n0:]; page = next((x for x in targets() if part in x['url']), None)
                if any('reloading' in l for l in lines):
                    back = [l for l in lines if 'back in' in l]
                    fcp = await ev(page, "(()=>{const p=performance.getEntriesByName('first-contentful-paint')[0],n=performance.getEntriesByType('navigation')[0];return [p?Math.round(performance.timeOrigin+p.startTime-%f):null,Math.round(performance.timeOrigin+n.domContentLoadedEventEnd-%f),Math.round(performance.timeOrigin+n.loadEventEnd-%f)]})()" % (t0, t0, t0), False) if page else None
                    r = 'decharge : [premier rendu, DOM pret, charge] %s ms ; journal : %s' % (fcp, back[-1].split('back in ')[-1] if back else '?')
                else:
                    shown = await ev(page, "window.__shown||0", False) if page else None
                    r = 'vivant ou endormi : %d ms' % (shown - t0) if isinstance(shown, (int, float)) and shown > t0 else 'non mesure (%s)' % shown
                say(label, r)
            await back_to(3, 'Marseille', 'example.org -> Marseille (quitte en dernier)')
            await back_to(4, 'example.org', 'Marseille -> example.org (4 s)')
            await back_to(3, 'Marseille', 'example.org -> Marseille (4 s)')
            await back_to(2, 'Paris', 'Marseille -> Paris (quitte 2 onglets avant)')
            await back_to(0, 'Lyon', 'Paris -> Lyon (le plus ancien)')
            await back_to(2, 'Paris', 'Lyon -> Paris (4 s)')
            await back_to(0, 'Lyon', 'Paris -> Lyon (4 s)')
            await back_to(1, 'example.com', 'Lyon -> example.com (ancien, page legere)')
            say('journal', [l.split('PLUME ')[-1] for l in log_lines()[start_log:] if 'PLUME tab' in l or 'TABS sleeping' in l][-16:])
            say('memoire, 5 onglets, example.com devant', memory(pid))
        elif SCEN == 'retour':
            import statistics as st
            MARK = "(()=>{if(window.__m12)return 1;window.__m12=1;document.addEventListener('visibilitychange',()=>{if(!document.hidden)requestAnimationFrame(()=>requestAnimationFrame(()=>{window.__shown=Date.now()}))});return 1})()"
            sites = ['fr.wikipedia.org/wiki/Lyon', 'example.com/', 'www.w3.org/', 'news.ycombinator.com/']
            find = lambda part: next((x for x in targets() if part in x['url']), None)
            await ev(t, "location.href='https://%s'" % sites[0]); await asyncio.sleep(4); await ev(find(sites[0]), MARK, False)
            for a, b in zip(sites, sites[1:]): await ev(find(a), "window.open('https://%s'),1" % b); await asyncio.sleep(4); await ev(find(b), MARK, False)
            async def go(i, wait):
                n0 = len(log_lines()); t0 = time.time() * 1000; u32.PostMessageW(hwnd, SHORTCUT, SELECT_TAB + i, 0); await asyncio.sleep(wait)
                lines = log_lines()[n0:]; page = find(sites[i]); reload = any('reloading' in l for l in lines)
                if reload:
                    v = await ev(page, "(()=>{const p=performance.getEntriesByName('first-contentful-paint')[0],n=performance.getEntriesByType('navigation')[0],o=performance.timeOrigin-%f;return [o,p?o+p.startTime:null,o+n.domContentLoadedEventEnd,o+n.loadEventEnd].map(x=>x===null?null:Math.round(x))})()" % t0, False)
                    back = [int(re.search(r'back in (\d+)', l).group(1)) for l in lines if 'back in' in l]
                    v = [v[0], v[1], back[-1] if back else None, v[2], v[3]] if isinstance(v, list) else None
                else:
                    v = await ev(page, 'window.__shown||0', False); v = round(v - t0) if isinstance(v, (int, float)) and v > t0 else None
                await ev(page, MARK, False); return reload, v
            live = [await go(i, 1.6) for i in [2, 3] * 4]
            ok = [v for rl, v in live if not rl and v is not None]; say('retour vivant (ms)', '%s  mediane %s' % ([v for _, v in live], round(st.median(ok)) if ok else '?'))
            aged = [await go(i, 3) for i in [0, 1, 2, 3] * 2]
            for i, name in enumerate(sites): say('  ' + name, [v for rl, v in (aged[i], aged[i + 4])])
            got = [v for rl, v in aged if rl and v]
            if got: say('retour decharge, medianes', {k: round(st.median([v[j] for v in got if v[j] is not None] or [-1])) for j, k in enumerate(('navigation', 'premier rendu', 'en place', 'DOM pret', 'charge'))})
            else: say('retour ancien (jamais decharge), mediane', round(st.median([v for _, v in aged if v is not None] or [-1])))
            say('memoire', memory(pid)['total'])
        OUT['log'] = [l for l in log_lines()[start_log:] if 'PLUME' in l][-20:]
    finally:
        if pid: subprocess.run(['taskkill', '/PID', str(pid), '/T', '/F'], capture_output=True)
        for k, v in old.items():
            if v is not None: setting(k, v)
        os.makedirs(os.path.join(ROOT, 'build', 'm10-tests'), exist_ok=True)
        json.dump(OUT, open(os.path.join(ROOT, 'build', 'm10-tests', 'fluid-%s-%s%s.json' % (SCEN, MODE, '-' + LABEL if LABEL else '')), 'w', encoding='utf-8'), indent=1, ensure_ascii=False)


if __name__ == '__main__':
    asyncio.run(run())
