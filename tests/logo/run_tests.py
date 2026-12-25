"""Fae's logo has one source, src/fae-logo.h: this fails when a former drawing of it comes back in src/ or assets/, when a
second copy of its wings appears, or when a picture made from it no longer matches.   python tests/logo/run_tests.py"""
import re, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FORMER = {'M119.82,114.75': 'the former single-tint wings', 'M119.82 114.75': 'the former single-tint wings', 'M1178.594 144': 'the original browser\'s flower',
          'brand-flower': 'the original browser\'s flower', 'logo-spin': 'the original browser\'s turning logo', 'halftone-logo': 'the logo in dots', 'gem-shape': 'the logo in smoke'}
SOURCE = ROOT / 'src/fae-logo.h'
WING = re.compile(r'58\.4 58\.4 0 0 1 136 122|46\.5 46\.5 0 0 1 134 138')
bad = []
for top in ('src', 'assets'):
    for f in sorted(p for p in (ROOT / top).rglob('*') if p.is_file()):
        rel = f.relative_to(ROOT).as_posix(); data = f.read_bytes().decode('latin-1')
        bad += ['%s: %s (%s)' % (rel, why, key) for key, why in FORMER.items() if key in data or key in rel]
        if f != SOURCE and WING.search(data): bad.append('%s: a second copy of the wings (use NativeChrome::FaeLogo)' % rel)
if not WING.search(SOURCE.read_text(encoding='utf-8')): bad.append('src/fae-logo.h: the wings are gone')
r = subprocess.run([sys.executable, str(ROOT / 'tools/release/make_logo.py'), '--check'], capture_output=True, text=True, encoding='utf-8')
if r.returncode: bad.append(r.stdout.strip() or r.stderr.strip())
print('\n'.join('FAIL ' + b for b in bad) or 'logo: OK (one source, no former drawing, pictures match)')
sys.exit(bool(bad))
