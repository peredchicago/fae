"""The README's pictures: py -3.12 readme_shots.py <build dir> <out dir>
A new profile, invented pages served on this machine. Only Fae's own window is captured."""
import http.server, sys, threading
from faelib import *

STARS = {'orion': ('Orion', '%23ffa98a', [(470, 70, 4), (640, 95, 5), (520, 200, 3), (560, 192, 3), (600, 184, 3), (480, 330, 4), (650, 310, 6)], [(0, 2), (1, 4), (2, 3), (3, 4), (2, 5), (4, 6), (0, 1)]),
         'cassiopee': ('Cassiopeia', '%23c9b6ff', [(380, 120, 4), (470, 230, 5), (560, 150, 5), (660, 250, 4), (740, 130, 3)], [(0, 1), (1, 2), (2, 3), (3, 4)]),
         'cygne': ('Cygnus', '%238fb8ff', [(560, 60, 6), (560, 170, 4), (560, 340, 4), (430, 210, 4), (700, 200, 4)], [(0, 1), (1, 2), (3, 1), (1, 4)])}
MORE = {'lune': ('Moon phases', '%23e4dcef'), 'jumelles': ('Choosing binoculars', '%2393d6b0'), 'meteo': ('Sky weather', '%2376c7e8'), 'pluies': ('Meteor showers', '%23ff8fa8'),
        'planetes': ('Planets this month', '%23f3a6d8'), 'carnet': ('My observing log', '%23a7a0ff')}
CSS = ('<!doctype html><html lang="en"><meta charset="utf-8"><title>%s</title><link rel="icon" href="data:image/svg+xml,<svg xmlns=%%22http://www.w3.org/2000/svg%%22 viewBox=%%220 0 16 16%%22><circle cx=%%228%%22 cy=%%228%%22 r=%%227%%22 fill=%%22%s%%22/></svg>">'
       '<style>body{margin:0;background:#0e1230;color:#eef0ff;font:17px/1.6 "Segoe UI",sans-serif}svg{display:block;width:100%%;height:430px;background:radial-gradient(ellipse at 50%% 110%%,#3a2f7a,#151a45 55%%,#0e1230)}'
       'main{max-width:760px;margin:0 auto;padding:28px 32px}h1{font-size:40px;line-height:1.1;font-weight:600;margin:0 0 10px}p{margin:0 0 14px;color:#c4c9ee}</style>%s')


def sky(name):
    title, tint, stars, lines = STARS[name]; dust = ''.join('<circle cx="%d" cy="%d" r="%.1f" fill="#fff" opacity="%.2f"/>' % (i * 7919 % 1120, i * 4513 % 420, .5 + i % 3 * .4, .25 + i % 5 * .12) for i in range(1, 150))
    draw = ''.join('<path d="M%d %dL%d %d" stroke="#c9b6ff" stroke-opacity=".6"/>' % (*stars[a][:2], *stars[b][:2]) for a, b in lines) + ''.join('<circle cx="%d" cy="%d" r="%d" fill="#fff"/>' % s for s in stars)
    return CSS % (title, tint, '<svg viewBox="0 0 1120 420" preserveAspectRatio="xMidYMid slice">%s%s</svg><main><h1>%s</h1><p>Sample page. You find a constellation by its brightest stars first, then join them one by one. No instrument needed.</p></main>' % (dust, draw, title))


class Site(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        n = self.path.strip('/'); page = sky(n) if n in STARS else CSS % (*MORE[n], '<main><h1>%s</h1><p>Sample page.</p></main>' % MORE[n][0]) if n in MORE else ''
        self.send_response(200 if page else 404); self.send_header('Content-Type', 'text/html; charset=utf-8'); self.end_headers(); self.wfile.write(page.encode())

    def log_message(self, *a): pass


site = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Site); threading.Thread(target=site.serve_forever, daemon=True).start(); base = 'http://localhost:%d/' % site.server_port
f = Fae(sys.argv[1], 'readme', 19378, 'ad-block=0\nrestore-tabs=0\n'); B.SHOTS = os.path.abspath(sys.argv[2])
open(os.path.join(f.dir, 'ui-language'), 'w', newline='\n').write('browser-ui-language 1\nlanguage=en\n')


def tab(name): f.launch(base + name).wait(20); asyncio.run(f.page('/' + name)); time.sleep(1)


def sheet(name):   # a sheet is a window of its own, over the main one: both in one picture
    sys.argv = [sys.argv[0], f.src, B.SHOTS, '1280x800']; import m15shots as M; M.composite(f.proc.pid, os.path.join(B.SHOTS, name + '.png'))


try:
    f.start(size=(1280, 800)); time.sleep(12); f.shoot('accueil')
    for name in ('cygne', 'cassiopee', 'orion'): tab(name)
    time.sleep(2); f.shoot('page')
    for name in MORE: tab(name)
    f.command(3013); time.sleep(2); f.shoot('onglets')
    f.command(ord('Y')); time.sleep(3); sheet('historique'); f.command(ord('Y')); time.sleep(1); f.command(ord('S')); time.sleep(3); f.shoot('reglages')
finally: f.stop()
