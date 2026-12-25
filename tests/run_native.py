"""Compiles and runs the native tests (tests/**/*_test.cpp): py -3.12 tests/run_native.py [name part ...]
  --jobs N        compiles side by side (default 3: some take more than 1 GB each)
  --compile-only  /  --run-only
Needs setup.ps1 and build-lottie.py first. Everything goes to build/tests: the programs, their logs, and a copy of src,
assets and tests that stands for the repository. A test never gets the repository itself: some erase the folder they are
given. Some tests open windows for a moment."""
import argparse, concurrent.futures, json, os, re, shutil, subprocess, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]; OUT = ROOT / 'build' / 'tests'; COPY = OUT / 'copy'; GPP = ROOT / 'tools/w64devkit/bin/g++.exe'
THORVG = ROOT / 'build/lottie-backend/src/libthorvg-1.a'; LOTTIE = OUT / 'native-lottie.o'
FLAGS = ['-std=c++17', '-O0', '-w', '-static', '-DTVG_STATIC', '-I' + str(ROOT / 'src'), '-I' + str(ROOT / 'deps/thorvg-1.1.3/inc'), '-I' + str(ROOT / 'deps/webview2/build/native/include')]
LIBS = ['-l' + n for n in 'd2d1 dwrite windowscodecs ole32 uuid comctl32 gdi32 dwmapi shlwapi shell32 user32 msimg32 oleacc oleaut32 crypt32 bcrypt winhttp ws2_32 advapi32 shcore'.split()]
ENV = dict(os.environ, PATH=str(GPP.parent) + os.pathsep + os.environ['PATH'])


def gpp(*args):
    return subprocess.run([str(GPP), *map(str, args)], cwd=ROOT, env=ENV, capture_output=True, text=True, errors='replace')


def compile_one(source):
    text = source.read_text(encoding='utf-8', errors='replace'); exe = OUT / (source.stem + '.exe')
    r = gpp(*FLAGS, *(['-municode'] if 'wmain' in text else []), source, LOTTIE, THORVG, '-o', exe, *LIBS)
    return None if r.returncode == 0 else 'does not compile: ' + next((l for l in r.stderr.splitlines() if 'error' in l or 'undefined' in l), r.stderr[-300:])


def run_one(source):
    exe = OUT / (source.stem + '.exe'); text = source.read_text(encoding='utf-8', errors='replace'); work = OUT / 'work' / source.stem
    if not exe.exists(): return 'not compiled'
    if work.exists(): shutil.rmtree(work)
    work.parent.mkdir(parents=True, exist_ok=True); fresh = 'exists(argv[1])' in text or 'must be new' in text   # these make their folder themselves
    if not fresh: work.mkdir()
    only_work = fresh or ('argc < 2' in text and 'argv[2]' not in text and not re.search(r'usage: \w+ <(repo )?root>', text)) or any(s in text for s in ('WorkFolder::Require(argv[1])', 'std::wstring(argv[1]) + L"\\\\promote-run"', 'std::wstring(argv[1]) + L"\\\\move-run"'))
    try: r = subprocess.run([str(exe), *([str(work)] if only_work else [str(COPY), str(work)])], cwd=COPY, env=ENV, capture_output=True, timeout=120)
    except subprocess.TimeoutExpired: return 'still running after 120 s'
    log = (r.stdout + r.stderr).decode('utf-8', 'replace'); (OUT / (source.stem + '.log')).write_text(log, encoding='utf-8')
    bad = sum(l.strip().upper().startswith(('FAIL', 'ÉCHEC', 'ECHEC')) for l in log.splitlines())
    return None if r.returncode == 0 else 'code %d, %d failed checks' % (r.returncode, bad)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('names', nargs='*'); p.add_argument('--jobs', type=int, default=3); p.add_argument('--compile-only', action='store_true'); p.add_argument('--run-only', action='store_true'); a = p.parse_args()
    if not GPP.exists() or not THORVG.exists(): raise SystemExit('Run setup.ps1 then build-lottie.py first.')
    tests = [f for f in sorted((ROOT / 'tests').rglob('*_test.cpp')) if not a.names or any(n in f.stem for n in a.names)]
    OUT.mkdir(parents=True, exist_ok=True); results = {}; start = time.time()
    if not a.run_only:
        r = gpp(*FLAGS, '-c', 'src/native-lottie.cpp', '-o', LOTTIE)
        if r.returncode: raise SystemExit(r.stderr)
        with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
            for f, bad in zip(tests, pool.map(compile_one, tests)): results[f.stem] = bad; bad and print(f.stem, bad[:300], flush=True)
    if not a.compile_only:
        if COPY.exists(): shutil.rmtree(COPY)
        for d in ('src', 'assets', 'tests'): shutil.copytree(ROOT / d, COPY / d, ignore=shutil.ignore_patterns('extensions', '__pycache__'))
        for f in tests: results[f.stem] = results.get(f.stem) or run_one(f); print('%-32s %s' % (f.stem, results[f.stem] or 'OK'), flush=True)
    bad = [n for n, r in results.items() if r]; (OUT / 'results.json').write_text(json.dumps(results, indent=1, ensure_ascii=False), encoding='utf-8')
    print('%d tests, %d failed, %d s' % (len(results), len(bad), time.time() - start)); return bool(bad)


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8'); sys.exit(main())
