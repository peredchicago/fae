"""The README's banner: py -3.12 readme_banner.py <page.png> <out.png> <line 1> <line 2>
The logo comes from src/fae-logo.h (its one source), the window is a real capture (readme_shots.py). Drawn by Edge, headless."""
import os, re, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]; page, out, one, two = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), sys.argv[3], sys.argv[4]
layers = re.findall(r'\{"(M[^"]+)", 0x(\w{6}), 0x(\w{6}), (\d+), (\d+), (\d+), (\d+)\}', (ROOT / 'src/fae-logo.h').read_text(encoding='utf-8')); assert len(layers) == 4
defs = ''.join('<linearGradient id="g%d" gradientUnits="userSpaceOnUse" x1="%s" y1="%s" x2="%s" y2="%s"><stop stop-color="#%s"/><stop offset="1" stop-color="#%s"/></linearGradient>' % (i, *l[3:7], l[1], l[2]) for i, l in enumerate(layers))
wing = ''.join('<path d="%s" fill="%s"/>' % (l[0], '#' + l[1] if l[1] == l[2] else 'url(#g%d)' % i) for i, l in enumerate(layers))
html = """<!doctype html><meta charset="utf-8"><style>@font-face{font-family:G;src:url("%s");font-weight:100 900}
*{box-sizing:border-box}html,body{margin:0;background:transparent}body{width:1280px;height:560px;overflow:hidden;border-radius:20px;background:linear-gradient(120deg,#1A1522 0%%,#2B2340 55%%,#4B3A7A 100%%);font-family:G;color:#F7F3FC;position:relative}
svg{position:absolute;left:58px;top:92px;width:132px}h1{position:absolute;left:68px;top:208px;margin:0;font-size:92px;line-height:1;font-weight:600;letter-spacing:-3px}p{position:absolute;left:72px;top:326px;margin:0;width:380px;font-size:25px;line-height:1.35;color:#CFC5DE}
img{position:absolute;left:500px;top:64px;width:900px;border-radius:12px;box-shadow:0 24px 70px #0009,0 0 0 1px #ffffff1f}</style><body><svg viewBox="24 58 208 144"><defs>%s</defs>%s<g transform="matrix(-1 0 0 1 256 0)">%s</g></svg><h1>Fae</h1><p>%s<br>%s</p><img src="%s">""" % (
    (ROOT / 'assets/fonts/Geist.ttf').as_uri(), defs, wing, wing, one, two, page.as_uri())
edge = next(p for p in (Path(os.environ[v]) / 'Microsoft/Edge/Application/msedge.exe' for v in ('ProgramFiles(x86)', 'ProgramFiles')) if p.exists())
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
    src = Path(d) / 'b.html'; src.write_text(html, encoding='utf-8')
    subprocess.run([str(edge), '--headless=new', '--disable-gpu', '--hide-scrollbars', '--allow-file-access-from-files', '--user-data-dir=' + d + '/p', '--force-device-scale-factor=1.5', '--default-background-color=00000000', '--window-size=1280,560', '--virtual-time-budget=4000', '--screenshot=' + str(out), src.as_uri()], check=True, timeout=90, capture_output=True)
print(out, out.stat().st_size)
