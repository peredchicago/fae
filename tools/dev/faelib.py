"""Shared helpers of the real tests: a fresh copy of a build, one Fae started / driven / stopped by the
script, UI Automation, CDP. `Fae(src, run_name, port, settings)`; only the processes it started are ever stopped."""
import asyncio, ctypes, ctypes.wintypes as wt, json, os, shutil, subprocess, sys, time, urllib.request
import psutil, websockets
sys.path.insert(0, os.path.dirname(__file__))
import plumebench as B   # noqa: E402 (window helpers only)
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
SHOTS = os.path.join(ROOT, 'build', 'captures')
u32 = ctypes.windll.user32
UIA = ("[Console]::OutputEncoding=[System.Text.Encoding]::UTF8\nAdd-Type -AssemblyName UIAutomationClient,UIAutomationTypes\n"
       "$A=[System.Windows.Automation.AutomationElement];$S=[System.Windows.Automation.TreeScope]\n")


def ps(script, timeout=120):
    r = subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-Command', script], capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=timeout)
    return r.stdout.strip()


class Fae:
    def __init__(self, src, name, port=19351, settings=''):
        self.src, self.port = os.path.abspath(src), port
        self.dir = os.path.join(ROOT, 'build', 'm14-tests', 'run-%s-%d' % (name, time.time()))
        os.makedirs(self.dir)
        for f in ('fae.exe', 'WebView2Loader.dll', 'version.json'): shutil.copy2(os.path.join(self.src, f), self.dir)
        shutil.copytree(os.path.join(self.src, 'assets'), os.path.join(self.dir, 'assets'))
        open(os.path.join(self.dir, 'settings'), 'w', encoding='utf-8', newline='\n').write('browser-settings 1\nconfirm-close-tabs=0\n' + settings)
        self.started, self.rows, self.proc, self.hwnd = {}, [], None, 0
        B.CDP, B.DIR, B.SHOTS = port, self.dir, SHOTS

    def say(self, k, v): self.rows.append([k, v]); print('%-60s %s' % (k, v), flush=True)

    def launch(self, *args, extra=''):
        env = dict(os.environ, WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS=('--remote-debugging-port=%d ' % self.port + extra).strip())
        p = subprocess.Popen([os.path.join(self.dir, 'fae.exe'), *args], cwd=self.dir, env=env)
        try: self.started[p.pid] = psutil.Process(p.pid).create_time()
        except psutil.Error: pass
        return p

    def start(self, *args, extra='', size=(1280, 820)):
        said = len(self.log('NAVIGATION OK')); self.proc = self.launch(*args, extra=extra); end = time.time() + 40; self.hwnd = 0
        while time.time() < end and not self.hwnd: self.hwnd = B.main_window(self.proc.pid); time.sleep(.4)
        u32.ShowWindow(self.hwnd, 9); u32.SetWindowPos(self.hwnd, 0, 0, 0, *size, 0x0040); self.front()
        end = time.time() + 60   # the first page waits while the ad blocker settles (first start)
        while time.time() < end and args and len(self.log('NAVIGATION OK')) == said and self.proc.poll() is None: time.sleep(.3)
        return self.hwnd

    def front(self):
        """In the foreground, as when someone uses it (Fae's permission prompts refuse a click while they are behind)."""
        k32 = ctypes.windll.kernel32; me = k32.GetCurrentThreadId(); other = u32.GetWindowThreadProcessId(u32.GetForegroundWindow(), None)
        if other and other != me: u32.AttachThreadInput(me, other, True)
        u32.BringWindowToTop(self.hwnd); u32.SetForegroundWindow(self.hwnd)
        if other and other != me: u32.AttachThreadInput(me, other, False)
        return u32.GetForegroundWindow() == self.hwnd

    def close(self, wait=30):
        u32.PostMessageW(self.hwnd, 0x0010, 0, 0)
        try: self.proc.wait(wait); return True
        except subprocess.TimeoutExpired: return False

    def stop(self):
        for pid, born in self.started.items():
            try:
                p = psutil.Process(pid)
                if abs(p.create_time() - born) < 1: p.kill()
            except psutil.Error: pass

    def command(self, cmd): u32.PostMessageW(self.hwnd, B.SHORTCUT, cmd, 0)

    def log(self, word='', skip=0):
        p = os.path.join(self.dir, 'prototype.log')
        lines = open(p, encoding='utf-8', errors='replace').read().splitlines() if os.path.exists(p) else []
        return [l for l in lines[skip:] if word in l]

    def targets(self, all=False):
        try: t = json.load(urllib.request.urlopen('http://127.0.0.1:%d/json/list' % self.port, timeout=3))
        except OSError: return []
        return t if all else [x for x in t if x['type'] == 'page']

    async def page(self, match, wait=40, skip=(), ready=True):
        end = time.time() + wait
        while time.time() < end:
            for t in self.targets(True):
                if match in t['url'] and t['id'] not in skip and t.get('webSocketDebuggerUrl') and (not ready or await self.ready(t)): return t
            await asyncio.sleep(.4)
        return None

    async def ready(self, t):   # a question asked while the page changes process is never answered: asked again
        try: return await asyncio.wait_for(self.js(t, 'document.readyState'), 3) == 'complete'
        except (asyncio.TimeoutError, OSError, websockets.WebSocketException): return False

    async def cdp(self, t, method, params=None):
        async with websockets.connect(t['webSocketDebuggerUrl'], max_size=None) as ws:
            await ws.send(json.dumps({'id': 1, 'method': method, 'params': params or {}}))
            while True:
                r = json.loads(await asyncio.wait_for(ws.recv(), 60))
                if r.get('id') == 1: return r

    async def js(self, t, code, gesture=False):
        r = await self.cdp(t, 'Runtime.evaluate', {'expression': code, 'returnByValue': True, 'awaitPromise': True, 'userGesture': gesture})
        x = r.get('result', {})
        if 'exceptionDetails' in x: return 'EXC ' + str(x['exceptionDetails'].get('exception', {}).get('description', x['exceptionDetails'].get('text')))[:300]
        return x.get('result', {}).get('value')

    def windows(self, pid=None):
        found = []; pids = {pid} if pid else set(self.started)
        @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
        def each(h, _):
            p = wt.DWORD(); u32.GetWindowThreadProcessId(h, ctypes.byref(p))
            if p.value in pids and u32.IsWindowVisible(h):
                c = ctypes.create_unicode_buffer(128); u32.GetClassNameW(h, c, 128); t = ctypes.create_unicode_buffer(256); u32.GetWindowTextW(h, t, 256); found.append((h, c.value, t.value))
            return True
        u32.EnumWindows(each, 0); return found

    def names(self):
        out = []
        for h, c, _ in self.windows(): out += ps(UIA + "$A::FromHandle([IntPtr]%d).FindAll($S::Descendants,[System.Windows.Automation.Condition]::TrueCondition)|%%{$_.Current.Name}" % h).splitlines()
        return [n for n in out if n]

    def toast(self, shot='', wait=6):
        """The text of Fae's notice (its own window), as a screen reader reads it."""
        end = time.time() + wait
        while time.time() < end:
            for h, c, t in self.windows():
                if 'Toast' in c:
                    if shot: self.shoot(shot, h)
                    return [t] + ps(UIA + "$e=$A::FromHandle([IntPtr]%d);$e.Current.Name;$e.FindAll($S::Descendants,[System.Windows.Automation.Condition]::TrueCondition)|%%{$_.Current.Name;$_.Current.HelpText}" % h).splitlines()
            time.sleep(.15)
        return None

    def invoke(self, start, wait=8, exact=False):
        """The first element of our windows whose name starts with `start`: Invoke."""
        end = time.time() + wait
        while True:
            for h, c, _ in self.windows():
                r = ps(UIA + r'''$e=$A::FromHandle([IntPtr]%d).FindAll($S::Descendants,[System.Windows.Automation.Condition]::TrueCondition)|?{$_.Current.Name%s'%s')}|select -First 1
if($e){$e.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke();'invoked: '+$e.Current.Name}''' % (h, '.Equals(' if exact else '.StartsWith(', start.replace("'", "''").replace('\u2019', '\u2019\u2019')))
                if r: return r
            if time.time() > end: return None
            time.sleep(.5)

    def shoot(self, name, hwnd=0): B.shoot(hwnd or self.hwnd, name)

    def save(self, name): json.dump(self.rows, open(os.path.join(SHOTS, name + '.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
