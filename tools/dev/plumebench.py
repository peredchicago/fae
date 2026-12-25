"""« Mode Plume » bench: python plumebench.py <fae.exe> <off|on> <yt|light> [--idle-min N] [--start] [--shots DIR]
Starts the TEST build with « plume » set as asked (restore-tabs off, so it starts on one Calme tab), then opens 10 tabs the
way a page does (window.open with a user gesture: the browser's own new-tab path), the last one in front: a YouTube video
playing (yt) or example.com (light). Measures private memory of fae.exe + every msedgewebview2.exe below it (Fae's
engine only): at start (--start), with the 10 tabs, after --idle-min minutes. Then goes back to the first tab and to the
last one (posted « select tab » commands, no keyboard or mouse) and reads « PLUME tab N back in X ms » from the log.
Writes build/plumebench-<off|on>-<yt|light>.json. Settings are put back; only the PIDs it started are stopped.
"""
import asyncio, ctypes, ctypes.wintypes as wt, json, os, re, subprocess, sys, time, urllib.request
import websockets
sys.path.insert(0, os.path.dirname(__file__))
import memmap

EXE, MODE, SCEN = (sys.argv[1:4] + ['', '', ''])[:3]; EXE = os.path.abspath(EXE)
IDLE = float(sys.argv[sys.argv.index('--idle-min') + 1]) if '--idle-min' in sys.argv else 0
SHOTS = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
DIR = os.path.dirname(EXE); ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
CDP = 19336
SITES = ['https://fr.wikipedia.org/wiki/Paris', 'https://github.com/', 'https://www.lemonde.fr/', 'https://developer.mozilla.org/fr/',
         'https://news.ycombinator.com/', 'https://www.rust-lang.org/', 'https://www.python.org/', 'https://duckduckgo.com/', 'https://www.w3.org/']
LAST = 'https://www.youtube.com/watch?v=aqz-KE-bpKQ' if SCEN == 'yt' else 'https://example.com/'
u32, g32, k32 = ctypes.windll.user32, ctypes.windll.gdi32, ctypes.windll.kernel32
u32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
SHORTCUT, SELECT_TAB = 0x8000 + 1, 3010


def ps(cmd): return subprocess.run(['powershell', '-NoProfile', '-Command', cmd], capture_output=True, text=True, encoding='utf-8', errors='replace', creationflags=0x08000000).stdout


KIND = {}
def tree(pid):
    rows = json.loads(ps("Get-CimInstance Win32_Process | Select-Object ProcessId,ParentProcessId,Name,CommandLine | ConvertTo-Json -Compress") or '[]', strict=False)
    kids = {}
    for r in rows: kids.setdefault(r['ParentProcessId'], []).append(r)
    out, stack = [(pid, 'fae.exe')], [pid]
    while stack:
        for r in kids.get(stack.pop(), []):
            cl = r.get('CommandLine') or ''; m = re.search(r'--type=([a-z-]+)', cl); sub = re.search(r'--utility-sub-type=([A-Za-z.]+)', cl)
            KIND[r['ProcessId']] = (m.group(1) if m else 'browser') + ('/' + sub.group(1).split('.')[-1] if sub else '') + (' ext' if '--extension-process' in cl else '')
            out.append((r['ProcessId'], r['Name'])); stack.append(r['ProcessId'])
    return out


def measure(pid):
    ui = None; eng = {'n': 0, 'private_mb': 0.0, 'ws_mb': 0.0}
    for p, name in tree(pid):
        h = k32.OpenProcess(0x0400 | 0x0010, False, p)
        if not h: continue
        c = memmap.counters(h); k32.CloseHandle(h)
        if p == pid: ui = c
        elif name.lower() == 'msedgewebview2.exe': eng['n'] += 1; eng['private_mb'] += c['private_mb']; eng['ws_mb'] += c['ws_mb']; eng.setdefault('procs', []).append('%s %.0f' % (KIND.get(p, '?'), c['private_mb']))
    return {'procs': sorted(eng.get('procs', []), key=lambda x: -float(x.rsplit(' ', 1)[1])),'ui_private_mb': round(ui['private_mb'], 1), 'engine_n': eng['n'], 'engine_private_mb': round(eng['private_mb'], 1),
            'total_private_mb': round(ui['private_mb'] + eng['private_mb'], 1), 'engine_ws_mb': round(eng['ws_mb'], 1)}


def setting(key, value):
    path = os.path.join(DIR, 'settings'); lines = (open(path, encoding='utf-8').read() if os.path.exists(path) else 'browser-settings 1\n').split('\n'); old = None   # a new profile has no settings yet
    for i, l in enumerate(lines):
        if l.startswith(key + '='): old = l[len(key) + 1:]; lines[i] = key + '=' + value
    if old is None: lines.insert(len(lines) - 1 if lines and lines[-1] == '' else len(lines), key + '=' + value)
    open(path, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines)); return old


def main_window(pid):
    found = []
    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def each(hwnd, _):
        p = wt.DWORD(); u32.GetWindowThreadProcessId(hwnd, ctypes.byref(p))
        if p.value == pid and u32.IsWindowVisible(hwnd) and not u32.GetWindow(hwnd, 4):   # GW_OWNER: a top-level, unowned
            r = wt.RECT(); u32.GetWindowRect(hwnd, ctypes.byref(r)); found.append(((r.right - r.left) * (r.bottom - r.top), hwnd))
        return True
    u32.EnumWindows(each, 0)
    return max(found)[1] if found else 0


class BIH(ctypes.Structure):
    _fields_ = [('biSize', wt.DWORD), ('biWidth', wt.LONG), ('biHeight', wt.LONG), ('biPlanes', wt.WORD), ('biBitCount', wt.WORD), ('biCompression', wt.DWORD),
                ('biSizeImage', wt.DWORD), ('biXPelsPerMeter', wt.LONG), ('biYPelsPerMeter', wt.LONG), ('biClrUsed', wt.DWORD), ('biClrImportant', wt.DWORD)]


def shoot(hwnd, name):
    """PNG of OUR window only (PrintWindow, PW_RENDERFULLCONTENT)."""
    if not SHOTS or not hwnd: return
    import struct, zlib
    os.makedirs(SHOTS, exist_ok=True)
    r = wt.RECT(); u32.GetWindowRect(hwnd, ctypes.byref(r)); w, h = r.right - r.left, r.bottom - r.top
    screen = u32.GetDC(None); dc = g32.CreateCompatibleDC(screen); bmp = g32.CreateCompatibleBitmap(screen, w, h); old = g32.SelectObject(dc, bmp)
    ok = u32.PrintWindow(wt.HWND(hwnd), dc, 2); info = BIH(ctypes.sizeof(BIH), w, -h, 1, 32, 0, 0, 0, 0, 0, 0); px = ctypes.create_string_buffer(w * h * 4)
    g32.GetDIBits(dc, bmp, 0, h, px, ctypes.byref(info), 0); g32.SelectObject(dc, old); g32.DeleteObject(bmp); g32.DeleteDC(dc); u32.ReleaseDC(None, screen)
    if not ok: return
    raw = bytearray(); p = px.raw
    for y in range(h):
        raw.append(0); row = p[y * w * 4:(y + 1) * w * 4]
        raw += bytes(b for x in range(0, len(row), 4) for b in (row[x + 2], row[x + 1], row[x]))
    chunk = lambda tag, data: struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)
    open(os.path.join(SHOTS, name + '.png'), 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(bytes(raw), 6)) + chunk(b'IEND', b''))


def targets():
    try: return [t for t in json.load(urllib.request.urlopen('http://127.0.0.1:%d/json' % CDP, timeout=5)) if t.get('type') == 'page']
    except Exception: return []


async def evaluate(target, expr, gesture=True):
    async with websockets.connect(target['webSocketDebuggerUrl'], max_size=None) as ws:
        await ws.send(json.dumps({'id': 1, 'method': 'Runtime.evaluate', 'params': {'expression': expr, 'userGesture': gesture, 'awaitPromise': True, 'returnByValue': True}}))
        while True:
            r = json.loads(await ws.recv())
            if r.get('id') == 1: return r.get('result', {}).get('result', {}).get('value')


async def newest(seen, wait=20):
    end = time.time() + wait
    while time.time() < end:
        for t in targets():
            if t['id'] not in seen and not t['url'].startswith('chrome-extension://'): seen.add(t['id']); return t
        await asyncio.sleep(.5)
    return None


def log_lines():
    path = os.path.join(DIR, 'prototype.log')
    try: return open(path, encoding='utf-8', errors='replace').read().splitlines()
    except OSError: return []


CHECKS = [
    ('youtube', 'https://www.youtube.com/watch?v=aqz-KE-bpKQ', "(()=>{const b=[...document.querySelectorAll('button')].find(b=>b.offsetParent&&/tout refuser|reject all/i.test((b.textContent||'')+' '+(b.getAttribute('aria-label')||'')));if(b){b.click();return 'consent'}const v=document.querySelector('video');if(!v)return 'novideo';v.play();return v.paused?'paused':'playing '+v.currentTime.toFixed(1)})()"),
    ('instagram', 'https://www.instagram.com/', "(()=>{const u=document.querySelector('input[name=username]');return (u?'login form ':'')+document.title+' '+document.body.innerText.length})()"),
    ('discord', 'https://discord.com/login', "(()=>{const e=document.querySelector('input[name=email]');return (e?'login form ':'')+document.title+' '+document.body.innerText.length})()"),
    ('google-docs', 'https://docs.google.com/document/u/0/', "document.title+' '+location.host+' '+document.body.innerText.length"),
    ('github', 'https://github.com/microsoft/WebView2Feedback', "(()=>{const r=document.querySelector('article.markdown-body, #readme');return (r?'readme ':'')+document.title+' '+document.body.innerText.length})()"),
]


async def check_sites(pid, hwnd, seen, out):
    cur = None
    for _ in range(40):
        ts = targets()
        if ts: cur = ts[0]; seen.update(t['id'] for t in ts); break
        await asyncio.sleep(.5)
    out['sites'] = {}
    for i, (name, url, expr) in enumerate(CHECKS):
        if i == 0: await evaluate(cur, 'location.href=%s' % json.dumps(url))
        else:
            await evaluate(cur, 'window.open(%s),1' % json.dumps(url)); t = await newest(seen)
            if t: cur = t
        await asyncio.sleep(12)
        values = []
        for _ in range(3):
            cur = next((t for t in targets() if t['id'] == cur['id']), None) or next((t for t in targets() if name.split('-')[0] in t['url']), cur)
            try: values.append(await asyncio.wait_for(evaluate(cur, expr), 10))
            except Exception as e: values.append('error ' + type(e).__name__)
            if name != 'youtube' or (values[-1] or '').startswith('playing'): break
            await asyncio.sleep(5)
        if name == 'youtube': await asyncio.sleep(4); values.append(await evaluate(cur, expr))
        out['sites'][name] = values; print(name, values, flush=True); shoot(hwnd, 'plume-site-' + name)
    out['rows'].append(('5 sites ouverts, GitHub au premier plan', measure(pid)))
    # Back to YouTube (unloaded under Plume): it reloads.
    u32.PostMessageW(hwnd, SHORTCUT, SELECT_TAB + 0, 0); await asyncio.sleep(12); shoot(hwnd, 'plume-site-youtube-retour')
    yt = next((t for t in targets() if 'youtube' in t['url']), None)
    out['sites']['youtube-retour'] = [await evaluate(yt, "location.href.includes('aqz-KE-bpKQ')+' '+(document.querySelector('video')?'video':'novideo')") if yt else 'no target']
    print('youtube-retour', out['sites']['youtube-retour'], flush=True)
    out['back'] = [l for l in log_lines() if 'PLUME tab' in l][-12:]


async def main():
    old = {k: setting(k, v) for k, v in (('restore-tabs', '0'), ('plume', '1' if MODE == 'on' else '0'))}
    start_log = len(log_lines())
    extra = sys.argv[sys.argv.index('--extra') + 1] if '--extra' in sys.argv else ''   # e.g. --disable-gpu (measured, not shipped)
    env = dict(os.environ, WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS=('--remote-debugging-port=%d ' % CDP + extra).strip())
    for _ in range(60):   # the engine of an earlier run still holding this profile: a new one cannot start (no page at all)
        if DIR.lower() not in ps("Get-CimInstance Win32_Process -Filter \"Name='msedgewebview2.exe'\" | Select-Object -ExpandProperty CommandLine").lower(): break
        time.sleep(.5)
    proc = subprocess.Popen([EXE], cwd=DIR, env=env); pid = proc.pid; out = {'mode': MODE, 'scenario': SCEN, 'extra': extra, 'rows': []}
    try:
        await asyncio.sleep(20); hwnd = main_window(pid)
        if '--start' in sys.argv: out['rows'].append(('démarrage (1 onglet Calme)', measure(pid))); print(out['rows'][-1], flush=True); shoot(hwnd, f'{MODE}-demarrage')
        seen = set(); cur = None
        if SCEN == 'sites':
            await check_sites(pid, hwnd, seen, out); return
        for _ in range(40):
            ts = targets()
            if ts: cur = ts[0]; seen.update(t['id'] for t in ts); break
            await asyncio.sleep(.5)
        await evaluate(cur, 'location.href=%s' % json.dumps(SITES[0])); await asyncio.sleep(8)
        cur = next((t for t in targets() if t['id'] == cur['id']), cur)
        for url in SITES[1:] + [LAST]:
            await evaluate(cur, 'window.open(%s),1' % json.dumps(url)); t = await newest(seen)
            if t: cur = t
            await asyncio.sleep(6)
        await asyncio.sleep(6)
        if SCEN == 'yt':
            for _ in range(6):   # the EU consent page, refused, then the video started with a gesture
                v = await evaluate(cur, "(()=>{const b=[...document.querySelectorAll('button')].find(b=>b.offsetParent&&/tout refuser|reject all/i.test((b.textContent||'')+' '+(b.getAttribute('aria-label')||'')));if(b){b.click();return 'consent'}"
                                        "const v=document.querySelector('video');if(!v)return 'novideo';const p=document.getElementById('movie_player');try{p.setPlaybackQualityRange('hd2160','hd2160');p.setPlaybackQuality('hd2160')}catch(e){}"   # 4K asked
                                        "v.muted=false;v.play();return v.paused?'paused':'playing '+v.currentTime.toFixed(1)})()")
                print('youtube:', v, flush=True)
                if v and v.startswith('playing') and float(v.split()[1]) > 3: break
                await asyncio.sleep(5); cur = next((t for t in targets() if 'youtube' in t['url']), cur)
        await asyncio.sleep(20)
        if SCEN == 'yt': out['video'] = await evaluate(cur, "(()=>{const v=document.querySelector('video'),q=v.getVideoPlaybackQuality();return v.videoWidth+'x'+v.videoHeight+' perdues '+q.droppedVideoFrames+'/'+q.totalVideoFrames})()"); print('video', out['video'], flush=True)
        out['rows'].append(('10 onglets, ' + ('YouTube en lecture' if SCEN == 'yt' else 'page légère') + ' au premier plan', measure(pid))); print(out['rows'][-1], flush=True)
        shoot(hwnd, f'{MODE}-{SCEN}-10-onglets')
        if IDLE:
            await asyncio.sleep(IDLE * 60)
            out['rows'].append(('après %g min' % IDLE, measure(pid))); print(out['rows'][-1], flush=True)
        # Back to the first tab, then the last one: each comes back from unloaded under Plume.
        u32.PostMessageW(hwnd, SHORTCUT, SELECT_TAB + 0, 0); await asyncio.sleep(1.2); shoot(hwnd, f'{MODE}-{SCEN}-retour-onglet1-1s'); await asyncio.sleep(8)
        shoot(hwnd, f'{MODE}-{SCEN}-retour-onglet1')
        u32.PostMessageW(hwnd, SHORTCUT, SELECT_TAB + 8, 0); await asyncio.sleep(10)
        out['rows'].append(('après retour sur 2 onglets', measure(pid))); print(out['rows'][-1], flush=True)
        out['back'] = [l for l in log_lines()[start_log:] if 'PLUME' in l or 'SETTINGS plume' in l][-30:]
        out['engine_args'] = open(os.path.join(DIR, 'engine-args'), encoding='utf-8', errors='replace').read() if os.path.exists(os.path.join(DIR, 'engine-args')) else ''
    finally:
        subprocess.run(['taskkill', '/PID', str(pid), '/T', '/F'], capture_output=True)
        for k, v in old.items():
            if v is not None: setting(k, v)
        dump(out)


def dump(out):
    json.dump(out, open(os.path.join(ROOT, 'build', 'plumebench-%s-%s%s.json' % (MODE, SCEN, '-' + out.get('extra', '').strip('-').replace(' ', '_') if out.get('extra') else '')), 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
    for n, m in out['rows']: print('| %s | %s |' % (n, m))
    for l in out.get('back', []): print(l)


if __name__ == '__main__':
    asyncio.run(main())
