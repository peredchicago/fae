"""Fae-Setup.exe from a finished release build.

  py -3.12 tools/release/build.py --preview --channel release --out build/release
  py -3.12 tools/release/package.py build/release [--iscc <ISCC.exe>]

The installer goes to <build>-setup/. Needs Inno Setup 6 (https://jrsoftware.org/isinfo.php).
--key <private key.pem>: also writes fae-update.txt, the signed description an installed Fae reads (src/self-update.h).
Publish both files in the same release, tagged v<version>. The key never belongs in the repository: whoever holds it can
update every installed Fae, and without it none can be updated. Needs `pip install cryptography`."""
from __future__ import annotations
import argparse, hashlib, json, os, subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PROGRAM = {'fae.exe', 'WebView2Loader.dll', 'version.json', 'assets'}


def describe(setup: Path, version: str, key_file: Path) -> Path:
    from cryptography.hazmat.primitives import hashes, serialization
    from cryptography.hazmat.primitives.asymmetric import ec, utils
    key = serialization.load_pem_private_key(key_file.read_bytes(), None); public = key.public_key().public_numbers()
    if f'"{public.x:064x}{public.y:064x}"' not in (ROOT / 'src/self-update.h').read_text(encoding='utf-8'):
        raise SystemExit('This key is not the one Fae checks (src/self-update.h, PublicKey)')
    data = setup.read_bytes()
    text = f'fae-update 1\nversion={version}\nsize={len(data)}\nsha256={hashlib.sha256(data).hexdigest()}\n'
    r, s = utils.decode_dss_signature(key.sign(text.encode('ascii'), ec.ECDSA(hashes.SHA256())))
    out = setup.with_name('fae-update.txt'); out.write_bytes(f'{text}signature={r:064x}{s:064x}\n'.encode('ascii')); return out


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('build', type=Path)
    p.add_argument('--iscc', type=Path, default=Path(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)')) / 'Inno Setup 6/ISCC.exe')
    p.add_argument('--key', type=Path); p.add_argument('--allow-dev', action='store_true', help='tests of the updates only')
    a = p.parse_args(); build = a.build.resolve()
    info = json.loads((build / 'version.json').read_text(encoding='utf-8'))
    if info['channel'] != 'release' and not a.allow_dev:   # a dev build honours the test switches and writes fuller logs
        raise SystemExit('Not a release build: build.py --channel release')
    extra = [f.name for f in build.iterdir() if f.name not in PROGRAM and not f.name.endswith(('-LICENSE.txt', '-NOTICE.txt'))]
    if extra:   # a profile, a log: this folder was used
        raise SystemExit(f'Not a clean build folder: {extra}')
    out = build.parent / (build.name + '-setup')
    subprocess.run([str(a.iscc), '/Qp', f'/DBuild={build}', f'/DVersion={info["version"]}', f'/O{out}', str(HERE / 'installer.iss')], check=True)
    setup = out / 'Fae-Setup.exe'
    print(f'{setup}\n{info["version"]}  {info["commit"]}  {setup.stat().st_size} bytes\nsha256 {hashlib.sha256(setup.read_bytes()).hexdigest()}')
    if a.key:
        print(describe(setup, info['version'], a.key))
    return 0


if __name__ == '__main__':
    sys.exit(main())
