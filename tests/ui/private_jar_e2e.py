"""« Privé » container leaves no trace, and the home clocks ring: py -3.12 tests/ui/private_jar_e2e.py <app folder>
<app folder> holds a preview build (portable) and is WIPED of its profile files. Local server, DevTools on a local
port, posted messages to this run's own window only; only the process this script starts is ever closed."""
import http.server, json, os, shutil, sys, threading, time
from pathlib import Path

sys.argv += ['.'] * (3 - len(sys.argv))
src = (Path(__file__).parent / 'containers_e2e.py').read_text(encoding='utf-8')
exec(src[:src.index('def state(fae, target):')].replace("'twitch.tv' in t['url']", "'127.0.0.1' in t['url']").replace('PORT = 9333', 'PORT = 9361'))

CONTROL, CLOSED, LEFT = 'ctlmark7731qz', 'privclosed5520kv', 'privleft9047xw'
exec(src[src.index('def clean():'):src.index('OUT.mkdir(')])


class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        name = self.path.strip('/').split('?')[0]
        body = f'<!doctype html><title>title-{name}</title><link rel="icon" href="/i-{name}.svg"><form><input name="q"></form>{name}'
        kind = 'text/html'
        if name.startswith('i-'): body, kind = f'<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16"><!--{name}--></svg>', 'image/svg+xml'
        self.send_response(200); self.send_header('Content-Type', kind); self.send_header('Cache-Control', 'max-age=86400')
        self.end_headers(); self.wfile.write(body.encode())

    def log_message(self, *a): pass


def traces(marker):
    found, unread = [], []
    needles = [marker.encode(), marker.encode('utf-16-le')]
    for f in APP.rglob('*'):
        if not f.is_file(): continue
        try: data = f.read_bytes()
        except OSError: unread.append(str(f.relative_to(APP))); continue
        if any(n in data or n in str(f).encode() for n in needles): found.append(str(f.relative_to(APP)))
    return found, unread


server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Page)
threading.Thread(target=server.serve_forever, daemon=True).start()
SITE = f'http://127.0.0.1:{server.server_port}/'
settings = b'browser-settings 1\nconfirm-close-tabs=0\nrestore-tabs=1\n'
fae = None
try:
    # 1. Countdown and Pomodoro ending with no home page open and the window minimised.
    clean(); (APP / 'home-extras').unlink(missing_ok=True)
    (APP / 'settings').write_bytes(settings)
    (APP / 'session').write_bytes(f'browser-session-2\n0\n1\n"{SITE}{CONTROL}"\n'.encode())
    now = int(time.time() * 1000)
    (APP / 'home-extras').write_bytes(f'timer=1\npomodoro=1\ncountdown-end={now + 15000}\npomo-end={now + 19000}\n'.encode())
    fae = Fae(); fae.wait_pages(1); u.ShowWindow(fae.window, 6); time.sleep(25)
    log = (APP / 'prototype.log').read_text(encoding='utf-8', errors='replace')
    check('HOME countdown ended' in log and 'HOME pomodoro period ended' in log, 'both clocks ended')
    check(log.count('HOME alarm sound played') == 2 and 'alarm sound failed' not in log, f'sound call succeeded {log.count("HOME alarm sound played")} times')
    u.ShowWindow(fae.window, 9); fae.close(); fae = None

    # 2. A Private page browsed and closed; 3. one still open at quitting.
    for marker, close_it in ((CLOSED, True), (LEFT, False)):
        os.environ['BROWSER_TEST_PRIVATE_JAR'] = SITE + marker
        fae = Fae(); pages = fae.wait_pages(2)
        private = [p for p in pages if marker in p['url']]; control = [p for p in pages if CONTROL in p['url']]
        check(len(private) == 1 and len(control) == 1 and private[0]['browserContextId'] != control[0]['browserContextId'], f'{marker}: its own engine profile')
        t = private[0]['targetId']
        fae.js(t, f'document.cookie="k={marker};max-age=86400";localStorage.setItem("k","{marker}");document.title="title-{marker}";'
                  f'history.pushState(0,"","/{marker}-pushed");document.querySelector("input").value="{marker}";document.querySelector("form").requestSubmit();1')
        time.sleep(3)
        fae.js(t, f'window.open("/{marker}-popup","_blank");1', gesture=True); time.sleep(4)
        check(any(marker + '-popup' in p['url'] for p in fae.pages()), f'{marker}: popup opened')
        if close_it:
            fae.shortcut(ord('W')); fae.shortcut(ord('W')); time.sleep(3)
            check(not any(marker in p['url'] for p in fae.pages()), f'{marker}: pages closed')
        fae.close(); fae = None
    os.environ.pop('BROWSER_TEST_PRIVATE_JAR')
    for marker in (CLOSED, LEFT):
        found, unread = traces(marker)
        check(not found, f'no trace of {marker}: {found}')
        check(not unread, f'every file was readable: {unread}')
    found, _ = traces(CONTROL)
    check(bool(found), f'control: the normal page IS found, so the search works: {found[:6]}')
    print(f'files searched: {sum(f.is_file() for f in APP.rglob("*"))}')
finally:
    if fae and fae.p.poll() is None: fae.p.kill()
    server.shutdown()
print(f'{len(failed)} failed')
sys.exit(1 if failed else 0)
