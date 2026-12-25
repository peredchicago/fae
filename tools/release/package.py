"""Fae-Setup.exe from a finished release build.

  py -3.12 tools/release/build.py --preview --channel release --out build/release
  py -3.12 tools/release/package.py build/release [--iscc <ISCC.exe>]

The installer goes to <build>-setup/. Needs Inno Setup 6 (https://jrsoftware.org/isinfo.php)."""
from __future__ import annotations
import argparse, hashlib, json, os, subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROGRAM = {'fae.exe', 'WebView2Loader.dll', 'version.json', 'assets'}


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('build', type=Path)
    p.add_argument('--iscc', type=Path, default=Path(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)')) / 'Inno Setup 6/ISCC.exe')
    a = p.parse_args(); build = a.build.resolve()
    info = json.loads((build / 'version.json').read_text(encoding='utf-8'))
    if info['channel'] != 'release':   # a dev build honours the test switches and writes fuller logs
        raise SystemExit('Not a release build: build.py --channel release')
    extra = [f.name for f in build.iterdir() if f.name not in PROGRAM and not f.name.endswith(('-LICENSE.txt', '-NOTICE.txt'))]
    if extra:   # a profile, a log: this folder was used
        raise SystemExit(f'Not a clean build folder: {extra}')
    out = build.parent / (build.name + '-setup')
    subprocess.run([str(a.iscc), '/Qp', f'/DBuild={build}', f'/DVersion={info["version"]}', f'/O{out}', str(HERE / 'installer.iss')], check=True)
    setup = out / 'Fae-Setup.exe'
    print(f'{setup}\n{info["version"]}  {info["commit"]}  {setup.stat().st_size} bytes\nsha256 {hashlib.sha256(setup.read_bytes()).hexdigest()}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
