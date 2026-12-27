"""The « Privé » container does not show the extensions' welcome pages: py -3.12 tests/ui/private_welcome_e2e.py <app folder> <work folder>
<app folder> holds a preview build (portable) and is WIPED of its profile files. A local extension opens a page three ways
when it is installed; the local server counts them. Installing it shows them (control), a Privé container must not."""
import base64, hashlib, http.server, json, os, shutil, sys, threading, time
from pathlib import Path

src = (Path(__file__).parent / 'containers_e2e.py').read_text(encoding='utf-8')
exec(src[:src.index('def state(fae, target):')].replace("'twitch.tv' in t['url']", "'127.0.0.1' in t['url']").replace('PORT = 9333', 'PORT = 9362'))
exec(src[src.index('def clean():'):src.index('OUT.mkdir(')])
hits = []


class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        hits.append(self.path); self.send_response(200); self.send_header('Content-Type', 'text/html'); self.end_headers()
        self.wfile.write(b'<!doctype html><title>t</title>page')

    def log_message(self, *a): pass


def welcomes(): return sorted(h for h in hits if h.startswith('/welcome'))


server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Page); threading.Thread(target=server.serve_forever, daemon=True).start()
SITE = f'http://127.0.0.1:{server.server_port}/'; fae = None
try:
    clean(); shutil.rmtree(APP / 'user-extensions', ignore_errors=True)
    (APP / 'settings').write_bytes(b'browser-settings 1\nconfirm-close-tabs=0\nrestore-tabs=1\n')
    (APP / 'session').write_bytes(f'browser-session-2\n0\n1\n"{SITE}control"\n'.encode())
    shutil.rmtree(OUT, ignore_errors=True); ext = OUT / 'welcome'; ext.mkdir(parents=True)
    key = b'fae welcome test'; ext_id = ''.join(chr(97 + int(c, 16)) for c in hashlib.sha256(key).hexdigest()[:32])
    (ext / 'manifest.json').write_text(json.dumps({'manifest_version': 3, 'key': base64.b64encode(key).decode(), 'name': 'Fae welcome test', 'version': '1', 'permissions': ['tabs'], 'background': {'service_worker': 'bg.js'},
        'content_scripts': [{'matches': ['http://127.0.0.1/*'], 'js': ['c.js'], 'run_at': 'document_start'}]}))
    (ext / 'c.js').write_text('document.documentElement.dataset.ext="on"')
    (ext / 'bg.js').write_text('chrome.runtime.onInstalled.addListener(d=>{if(d.reason!=="install")return;fetch("%sran").catch(()=>{});'
        'chrome.tabs.create({url:"%swelcome-tab"});chrome.windows.create({url:"%swelcome-window"});setTimeout(()=>chrome.tabs.create({url:"%swelcome-late"},()=>{}),2000)})' % ((SITE,) * 4))
    os.environ['BROWSER_TEST_EXTENSION'] = str(ext)
    fae = Fae(); fae.wait_pages(1); time.sleep(12); fae.close(); fae = None
    os.environ.pop('BROWSER_TEST_EXTENSION')
    print('installed:', hits, flush=True); check(bool(welcomes()), 'control: installing the extension shows its welcome page')
    # As a store install: its folder is Fae's own (an unknown folder there is removed at start, hence the copy only now).
    mine = APP / 'user-extensions' / 'welcome'; mine.parent.mkdir(exist_ok=True); shutil.copytree(ext, mine)
    (APP / 'user-extensions' / 'installed.txt').write_bytes(f'{ext_id}\t0\t{mine}\n'.encode())
    for turn in (1, 2):
        shutil.rmtree(APP / 'sessions', ignore_errors=True)   # else the last run's window opens too
        (APP / 'session').write_bytes(f'browser-session-2\n0\n1\n"{SITE}control"\n'.encode())
        hits.clear(); os.environ['BROWSER_TEST_PRIVATE_JAR'] = SITE + 'secret'
        fae = Fae(); fae.wait_pages(2); time.sleep(12)
        private = [p for p in fae.pages() if 'secret' in p['url']]
        ran = [fae.js(p['targetId'], 'document.documentElement.dataset.ext||""') for p in private]; check(ran == ['on'], f'{turn}: the extension runs in the container: {ran} {[p["url"] for p in private]}')
        print('private:', hits, flush=True); check(not welcomes(), f'{turn}: no welcome page: {welcomes()}')
        fae.shot(f'private-welcome-{turn}'); fae.close(); fae = None
finally:
    if fae and fae.p.poll() is None: fae.p.kill()
    server.shutdown()
print(f'{len(failed)} failed')
sys.exit(1 if failed else 0)
