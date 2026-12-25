"""Every picture of Fae's logo, made from its one source in the code (src/fae-logo.h: wings, gradients, scales, tile).

  python tools/release/make_logo.py            writes assets/browser.png (the app tile, 512; the README shows it)
  python tools/release/make_logo.py --check    fails when a committed picture no longer matches the source
  python tools/release/make_logo.py --png F SIZE [--tile]   one PNG, for the comparison sheet

The two app icons (src/icons/browser-live.ico, browser-preview.ico) are the validated file: --check compares their 256 px
image with the source and never rewrites them. Needs Pillow; no build does.
"""
from __future__ import annotations
import math, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = (ROOT / 'src/fae-logo.h').read_text(encoding='utf-8')
LAYERS = [(m[0], int(m[1], 16), int(m[2], 16), *(float(v) for v in m[3].split(',')))
          for m in re.findall(r'\{"(M[^"]+)", 0x(\w{6}), 0x(\w{6}), ([-\d., ]+)\}', SRC)]
num = lambda name: float(re.search(r'\b%s = ([\d.]+)' % name, SRC)[1])
CX, CY, PY, SCALE, SMALL, BELOW, RADIUS = (num(n) for n in ('centreX', 'centreY', 'placeY', 'scale', 'smallScale', 'smallBelow', 'tileRadius'))
TILE = [int(re.search(r'%s = 0x(\w{6})' % n, SRC)[1], 16) for n in ('tileTop', 'tileBottom')]
assert len(LAYERS) == 4, 'src/fae-logo.h: four layers expected'
rgb = lambda c: (c >> 16, c >> 8 & 255, c & 255)


def flat(d: str, steps: int = 64) -> list[tuple[float, float]]:
    """M, C, A (circular, small, sweep 1) and Z, absolute: the only commands of the source."""
    out, cur = [], (0.0, 0.0)
    for cmd, args in re.findall(r'([MCAZ])([-\d.\s]*)', d):
        v = [float(x) for x in args.split()]
        if cmd == 'M': cur = (v[0], v[1]); out.append(cur)
        elif cmd == 'C':
            a, b, c, e = cur, (v[0], v[1]), (v[2], v[3]), (v[4], v[5])
            out += [tuple((1 - t) ** 3 * a[i] + 3 * (1 - t) ** 2 * t * b[i] + 3 * (1 - t) * t * t * c[i] + t ** 3 * e[i] for i in (0, 1)) for t in (s / steps for s in range(1, steps + 1))]; cur = e
        elif cmd == 'A':
            r, e = v[0], (v[5], v[6]); mx, my = (cur[0] + e[0]) / 2, (cur[1] + e[1]) / 2; h = math.hypot(e[0] - cur[0], e[1] - cur[1]) / 2; k = math.sqrt(r * r - h * h)
            cx, cy = mx - (e[1] - cur[1]) / (2 * h) * k, my + (e[0] - cur[0]) / (2 * h) * k
            a0 = math.atan2(cur[1] - cy, cur[0] - cx); span = (math.atan2(e[1] - cy, e[0] - cx) - a0) % (2 * math.pi); assert span < math.pi
            out += [(cx + r * math.cos(a0 + span * s / steps), cy + r * math.sin(a0 + span * s / steps)) for s in range(1, steps + 1)]; cur = e
    return out


def draw(size: int, tile: bool = False, over: int = 4):
    """The logo as an RGBA image; like the interface, its wings fill more of the box at small sizes."""
    from PIL import Image, ImageDraw
    n, k = size * over, size * over / 256; w = SMALL if size < BELOW else SCALE
    img = Image.new('RGBA', (n, n))
    if tile:
        ramp = Image.new('RGBA', (1, n)); ramp.putdata([tuple(round(a + (b - a) * y / (n - 1)) for a, b in zip(rgb(TILE[0]), rgb(TILE[1]))) + (255,) for y in range(n)])
        mask = Image.new('L', (n, n)); ImageDraw.Draw(mask).rounded_rectangle((0, 0, n - 1, n - 1), RADIUS * k, fill=255); img.paste(ramp.resize((n, n)), (0, 0), mask)
    for mirror in (False, True):
        for d, a, b, x1, y1, x2, y2 in LAYERS:
            place = lambda p: (((256 - p[0] if mirror else p[0]) - CX) * w + CX, (p[1] - CY) * w + PY)
            mask = Image.new('L', (n, n)); ImageDraw.Draw(mask).polygon([(x * k, y * k) for x, y in map(place, flat(d))], fill=255)
            if a == b: ink = Image.new('RGBA', (n, n), rgb(a) + (255,))
            else:   # the gradient, computed on a small grid and stretched (it is linear)
                g = 64; ink = Image.new('RGBA', (g, g)); den = (x2 - x1) ** 2 + (y2 - y1) ** 2; px = []
                for j in range(g):
                    for i in range(g):
                        x, y = ((i + .5) * 256 / g - CX) / w + CX, ((j + .5) * 256 / g - PY) / w + CY; x = 256 - x if mirror else x
                        t = min(1, max(0, ((x - x1) * (x2 - x1) + (y - y1) * (y2 - y1)) / den)); px.append(tuple(round(p + (q - p) * t) for p, q in zip(rgb(a), rgb(b))) + (255,))
                ink.putdata(px); ink = ink.resize((n, n), Image.BICUBIC)
            img.paste(ink, (0, 0), mask)
    # premultiplied reduction: no dark fringe on the wings' edges
    return img.convert('RGBa').resize((size, size), Image.BOX).convert('RGBA')


def far(a, b) -> float:
    """Mean difference per channel (0..255) of two pictures laid on the same night."""
    from PIL import Image, ImageChops, ImageStat
    lay = lambda i: Image.alpha_composite(Image.new('RGBA', i.size, (43, 35, 64, 255)), i.convert('RGBA')).convert('RGB')
    return sum(ImageStat.Stat(ImageChops.difference(lay(a), lay(b))).mean) / 3


def check() -> list[str]:
    from PIL import Image
    bad = []
    for p, want in ((ROOT / 'assets/browser.png', draw(512, True)), *((f, draw(256, True)) for f in sorted((ROOT / 'src/icons').glob('*.ico')))):
        im = Image.open(p)
        if p.suffix == '.ico': im.size = (256, 256)
        gap = far(im, want) if im.size == want.size else 999
        if gap > 2: bad.append('%s is not the logo of src/fae-logo.h (gap %.1f)' % (p.relative_to(ROOT), gap))
    return bad


if __name__ == '__main__':
    if '--check' in sys.argv: bad = check(); print('\n'.join(bad) or 'logo pictures: OK'); sys.exit(bool(bad))
    elif '--png' in sys.argv: i = sys.argv.index('--png'); draw(int(sys.argv[i + 2]), '--tile' in sys.argv).save(sys.argv[i + 1])
    else:
        draw(512, True).save(ROOT / 'assets/browser.png', optimize=True); print('written:', check() or 'OK')
