"""« Ouvrir le lien dans une nouvelle fenêtre » opens a window, not a tab: py -3.12 linkwindow.py <build dir>
A page served on 127.0.0.1, its link right-clicked (CDP), the menu's entry invoked (UI Automation): in a normal window,
then in a private one. A click with Ctrl must still give a tab. Only the processes of the test's own folder are stopped."""
import http.server, sys, threading
from faelib import *

PAGE = '<!doctype html><title>%s</title><body style="margin:0"><a href="/arrivee" style="display:block;width:400px;height:200px;background:#cde">%s</a>'


class Site(http.server.BaseHTTPRequestHandler):
    seen = []

    def do_GET(self):
        name = self.path.strip('/') or 'depart'; self.seen.append(name); body = (PAGE % (name, name)).encode()
        self.send_response(200); self.send_header('Content-Type', 'text/html; charset=utf-8'); self.end_headers(); self.wfile.write(body)

    def log_message(self, *a): pass


def ours(f):
    out = []
    for p in psutil.process_iter(['name', 'exe', 'cmdline', 'create_time']):
        if (p.info['name'] or '') == 'fae.exe' and os.path.dirname(p.info['exe'] or '').lower() == f.dir.lower(): out.append(p); f.started.setdefault(p.pid, p.info['create_time'])
    return out


def until(test, secs):
    end = time.time() + secs
    while time.time() < end:
        if test(): return True
        time.sleep(.3)
    return False


def mouse(f, target, button, modifiers=0):
    async def go():
        for kind in ('mousePressed', 'mouseReleased'):
            await f.cdp(target, 'Input.dispatchMouseEvent', {'type': kind, 'x': 100, 'y': 60, 'button': button, 'clickCount': 1, 'modifiers': modifiers})
    asyncio.run(go())


def run(src, private, base):
    f = Fae(src, 'linkwindow' + ('-private' if private else ''), 19377, 'ad-block=0\nrestore-tabs=0\nreduce-motion=1\n'); ok = []
    def check(what, good, detail=''): ok.append(bool(good)); print('%s  %s  %s' % ('OK  ' if good else 'RATÉ', what, detail), flush=True)
    try:
        f.start(*(['--private'] if private else []), base + 'depart'); page = asyncio.run(f.page('/depart')); Site.seen.clear()
        mouse(f, page, 'right'); time.sleep(1); said = f.invoke('Ouvrir le lien dans une nouvelle fenêtre', 10) or f.invoke('Open link in new window', 2)
        check('the menu has the entry', said, said)
        check('a second fae.exe', until(lambda: len(ours(f)) == 2, 20), len(ours(f)))
        check('the link is loaded, once', until(lambda: Site.seen.count('arrivee') == 1, 25), Site.seen)
        time.sleep(3); new = [p for p in ours(f) if p.pid != f.proc.pid]
        titles = [t for p in new for h, c, t in f.windows(p.pid) if 'arrivee' in t]; mine = [t for h, c, t in f.windows(f.proc.pid)]
        check('it is in the new window', titles, titles); check('the first window keeps its page', any('depart' in t for t in mine) and not any('arrivee' in t for t in mine), [t for t in mine if t])
        check('private like its page' if private else 'a normal window', all(('--private' in p.info['cmdline']) == private for p in new))
        if private: files = [p for d, _, n in os.walk(f.dir) for p in (os.path.join(d, x) for x in n) if os.path.basename(p).startswith('session') and b'arrivee' in open(p, 'rb').read()]; check('no session file holds the link', not files, files)
        before = len(ours(f)); mouse(f, page, 'left', 2)
        check('Ctrl+click: still a tab', until(lambda: Site.seen.count('arrivee') == 2, 15) and len(ours(f)) == before, len(ours(f)))
    finally: ours(f); f.stop()
    return all(ok)


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8'); site = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Site); threading.Thread(target=site.serve_forever, daemon=True).start()
    base = 'http://127.0.0.1:%d/' % site.server_port; good = [run(sys.argv[1], p, base) for p in (False, True)]; print('PASS' if all(good) else 'FAIL'); sys.exit(not all(good))
