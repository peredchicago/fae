"""Links that open behind the page, or in front: py -3.12 tests/ui/open_behind_e2e.py <app folder> <work folder>
<app folder> holds a preview build (portable) and is WIPED of its profile files. Local pages; the clicks are the engine's
own (DevTools Input.dispatchMouseEvent: trusted, no real mouse). One tab opened per case, in the page or in its frame."""
import http.server, os, shutil, sys, threading, time
from pathlib import Path

src = (Path(__file__).parent / 'containers_e2e.py').read_text(encoding='utf-8')
exec(src[:src.index('def state(fae, target):')].replace("'twitch.tv' in t['url']", "'127.0.0.1' in t['url']").replace('PORT = 9333', 'PORT = 9372'))
exec(src[src.index('def clean():'):src.index('OUT.mkdir(')])
OUT.mkdir(parents=True, exist_ok=True)
MAIN = '''<!doctype html><title>main</title><style>*{margin:0}a,button,iframe{position:absolute;left:0;width:300px;height:50px;display:block}</style>
<a href=/plain style=top:0>plain</a><a href=/blank target=_blank style=top:60px>blank</a><button style=top:120px onclick="window.open('/script')">open</button>
<button style=top:180px onclick="window.open('/sized','','width=500,height=400')">sized</button><button style=top:240px onclick="setTimeout(()=>window.open('/late'),1500)">late</button>
<iframe style="top:300px;border:0" src="http://localhost:PORT/frame"></iframe>
<video style="position:absolute;top:360px;width:300px;height:50px" id=v></video>'''
FRAME = '<!doctype html><title>frame</title><style>*{margin:0}</style><a href="http://127.0.0.1:PORT/framed" style="display:block;height:50px">framed</a>'


class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = {'/main': MAIN, '/frame': FRAME}.get(self.path, f'<!doctype html><title>{self.path}</title>{self.path}').replace('PORT', str(server.server_port)).encode()
        self.send_response(200); self.send_header('Content-Type', 'text/html'); self.send_header('Content-Length', str(len(body))); self.end_headers()
        try: self.wfile.write(body)
        except OSError: pass

    def log_message(self, *a): pass


server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Page); server.daemon_threads = True
threading.Thread(target=server.serve_forever, daemon=True).start(); SITE = f'http://127.0.0.1:{server.server_port}'
CTRL, SHIFT = 2, 8


def click(fae, target, y, button='left', keys=0):
    fae.js(target, '1'); s = fae.sessions[target]; bit = {'left': 1, 'middle': 4}[button]
    fae.cdp.call('Input.dispatchMouseEvent', s, type='mouseMoved', x=40, y=y, modifiers=keys)
    for kind, held in (('mousePressed', bit), ('mouseReleased', 0)): fae.cdp.call('Input.dispatchMouseEvent', s, type=kind, x=40, y=y, button=button, buttons=held, clickCount=1, modifiers=keys)


def case(fae, main, what, y, path, behind, button='left', keys=0):
    click(fae, main, y, button, keys); new = None
    for _ in range(40):
        new = next((t for t in fae.pages() if t['url'] == SITE + path), None)
        if new: break
        time.sleep(.25)
    if not new: check(False, f'{what}: no tab opened'); return
    time.sleep(1.5); front = fae.js(main, 'document.visibilityState') == 'hidden'; seen = fae.js(new['targetId'], 'document.visibilityState')
    check(front != behind and seen == ('hidden' if behind else 'visible'), f'{what}: {"in front" if front else "behind"} (the new page says {seen}), loaded « {fae.js(new["targetId"], "document.title")} »')
    if behind: fae.shot('behind-' + path[1:])
    fae.cdp.call('Target.closeTarget', targetId=new['targetId']); time.sleep(1.5)
    if fae.js(main, 'document.visibilityState') != 'visible': fae.shortcut(3010)


clean(); (APP / 'ui-language').write_bytes(b'browser-ui-language 1\nlanguage=en\n')
(APP / 'settings').write_bytes(b'browser-settings 1\nconfirm-close-tabs=0\nrestore-tabs=1\nad-block=0\n')
(APP / 'session').write_bytes(f'browser-session-2\n0\n1\n"{SITE}/main"\n'.encode())
fae = Fae()
try:
    main = fae.wait_pages(1)[0]['targetId']; time.sleep(3)
    case(fae, main, 'middle click', 25, '/plain', True, 'middle')
    case(fae, main, 'Ctrl+click', 25, '/plain', True, keys=CTRL)
    case(fae, main, 'Ctrl+Shift+click', 25, '/plain', False, keys=CTRL | SHIFT)
    case(fae, main, 'click on target=_blank', 85, '/blank', False)
    case(fae, main, 'middle click on target=_blank', 85, '/blank', True, 'middle')
    case(fae, main, 'click on target=_blank, after a middle click', 85, '/blank', False)
    case(fae, main, 'window.open from a click', 145, '/script', False)
    case(fae, main, 'window.open with a size', 205, '/sized', False)
    case(fae, main, 'window.open 1.5 s after the click', 265, '/late', False)
    u.SendMessageW(fae.window, 0x0210, 0x0207, 0); time.sleep(.3)   # DevTools clicks send no WM_PARENTNOTIFY, a real press does: said by hand here
    case(fae, main, 'middle click in a frame of another site', 325, '/framed', True, 'middle')
    check(len(fae.pages()) == 1 and fae.js(main, 'document.visibilityState') == 'visible', 'the first page is alone again, on screen')
    fae.close()
finally:
    if fae.p.poll() is None: fae.p.kill()
print(f'{len(failed)} failed'); sys.exit(1 if failed else 0)
